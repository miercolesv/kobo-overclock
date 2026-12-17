// SPDX-License-Identifier: GPL-2.0
/*
 * Everyday CPU overclock for the Kobo Clara BW (N365) on firmware 4.46.23852
 * only. Nothing is written to storage: a reboot without the module is stock.
 *
 * Adds one operating point above 1 GHz as a normal step of the CPU's
 * frequency table, so whichever governor is active can use it and drop back
 * when idle. The step survives touch boost and sleep. A temperature guard
 * removes it from the policy while the CPU is warm (on at 60 C, off below
 * 55 C), below the first MediaTek trip at 65 C. Unloading returns the CPU to
 * the stock table.
 */
#include <linux/module.h>
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/pm_opp.h>
#include <linux/clk.h>
#include <linux/kallsyms.h>
#include <linux/string.h>
#include <linux/notifier.h>
#include <linux/thermal.h>
#include <linux/workqueue.h>
#include <linux/jiffies.h>

#define STOCK_KHZ 1000000
#define STOCK_ROWS 5
#define TARGET_ADDR 0xc0479ae4UL /* mtk_cpufreq_set_target in e5649aba8 */
#define HOT_MC 60000
#define COOL_MC 55000
#define POLL_MS 2000

static unsigned int khz = 1303000;
module_param(khz, uint, 0444);
MODULE_PARM_DESC(khz, "Top speed in kHz, 1050000 to 1400000 (default 1303000)");

static const struct {
	unsigned int khz, uv;
} points[] = {
	{ 1000000, 725000 },
	{ 1133000, 750000 },
	{ 1266000, 775000 },
	{ 1400000, 800000 },
};
#define UV_STEP 6250

static unsigned int voltage_for(unsigned int target)
{
	unsigned int i, uv;

	if (target < 1050000 || target > 1400000 || target % 1000)
		return 0;
	for (i = 1; i < ARRAY_SIZE(points); i++) {
		if (target > points[i].khz)
			continue;
		uv = points[i - 1].uv + DIV_ROUND_UP((target - points[i - 1].khz) *
			(points[i].uv - points[i - 1].uv),
			points[i].khz - points[i - 1].khz);
		return roundup(uv, UV_STEP);
	}
	return 0;
}

static struct cpufreq_frequency_table table[STOCK_ROWS + 2];
static struct cpufreq_frequency_table *stock_table;
static struct thermal_zone_device *tz;
static unsigned long added_hz;
static bool hot = true;		/* until the first reading says otherwise */
static bool leaving;
static bool warned;

static void read_temperature(void)
{
	int mc;

	if (thermal_zone_get_temp(tz, &mc)) {
		hot = true;	/* an unreadable sensor counts as warm */
		return;
	}
	if (mc >= HOT_MC)
		hot = true;
	else if (mc < COOL_MC)
		hot = false;
}

/* Runs after MediaTek's thermal notifier, which caps at its own 1 GHz top. */
static int oc_policy(struct notifier_block *nb, unsigned long val, void *data)
{
	struct cpufreq_policy *pol = data;

	if (val != CPUFREQ_ADJUST || pol->cpu != 0)
		return NOTIFY_DONE;
	if (hot || leaving)
		cpufreq_verify_within_limits(pol, 0, STOCK_KHZ);
	else if (pol->max >= STOCK_KHZ)
		pol->max = khz;
	return NOTIFY_OK;
}

static struct notifier_block policy_nb = {
	.notifier_call = oc_policy,
	.priority = -1,
};

static void poll(struct work_struct *work);
static DECLARE_DELAYED_WORK(poll_work, poll);

static void poll(struct work_struct *work)
{
	struct cpufreq_policy *policy;
	bool was_hot = hot;

	read_temperature();
	if (hot != was_hot) {
		pr_info("clara_oc: %s, top speed %u kHz\n",
			hot ? "warm" : "cool", hot ? STOCK_KHZ : khz);
		cpufreq_update_policy(0);
	}
	policy = cpufreq_cpu_get(0);
	if (policy) {
		unsigned long hz = clk_get_rate(policy->clk);

		if (!warned && policy->cur == khz &&
		    (hz + 1000000 < khz * 1000UL || hz > khz * 1000UL + 1000000)) {
			pr_warn("clara_oc: PLL at %lu Hz for %u kHz: this chip refuses the speed\n",
				hz, khz);
			warned = true;
		}
		cpufreq_cpu_put(policy);
	}
	schedule_delayed_work(&poll_work, msecs_to_jiffies(POLL_MS));
}

static int __init clara_opp_init(void)
{
	struct device *cpu_dev = get_cpu_device(0);
	struct cpufreq_policy *policy;
	const char *driver = cpufreq_get_current_driver();
	unsigned int uv = voltage_for(khz), i;
	int ret;

	if (!uv)
		return -EINVAL;
	if (!cpu_dev || !driver || strcmp(driver, "mtk-cpufreq"))
		return -ENODEV;
	if (kallsyms_lookup_name("mtk_cpufreq_set_target") != TARGET_ADDR) {
		pr_err("clara_oc: unexpected kernel build\n");
		return -ENODEV;
	}
	tz = thermal_zone_get_zone_by_name("mtktscpu");
	if (IS_ERR(tz))
		return PTR_ERR(tz);
	read_temperature();
	if (hot) {
		pr_err("clara_oc: CPU warm or sensor unreadable\n");
		return -EBUSY;
	}
	policy = cpufreq_cpu_get(0);
	if (!policy)
		return -ENODEV;

	down_write(&policy->rwsem);
	ret = -EBUSY;
	if (!policy->freq_table || policy->cpuinfo.max_freq != STOCK_KHZ)
		goto unlock;
	for (i = 0; i < STOCK_ROWS; i++)
		if (policy->freq_table[i].frequency == CPUFREQ_TABLE_END)
			goto unlock;
	if (policy->freq_table[STOCK_ROWS - 1].frequency != STOCK_KHZ ||
	    policy->freq_table[STOCK_ROWS].frequency != CPUFREQ_TABLE_END)
		goto unlock;
	ret = dev_pm_opp_add(cpu_dev, khz * 1000UL, uv);
	if (ret)
		goto unlock;
	added_hz = khz * 1000UL;
	memcpy(table, policy->freq_table, STOCK_ROWS * sizeof(*table));
	table[STOCK_ROWS].driver_data = STOCK_ROWS;
	table[STOCK_ROWS].frequency = khz;
	table[STOCK_ROWS + 1].frequency = CPUFREQ_TABLE_END;
	stock_table = policy->freq_table;
	policy->freq_table = table;
	policy->cpuinfo.max_freq = khz;
	if (policy->user_policy.max >= STOCK_KHZ)
		policy->user_policy.max = khz;
unlock:
	up_write(&policy->rwsem);
	cpufreq_cpu_put(policy);
	if (ret)
		return ret;

	ret = cpufreq_register_notifier(&policy_nb, CPUFREQ_POLICY_NOTIFIER);
	if (ret) {
		policy = cpufreq_cpu_get(0);
		down_write(&policy->rwsem);
		policy->freq_table = stock_table;
		policy->cpuinfo.max_freq = STOCK_KHZ;
		policy->user_policy.max = min(policy->user_policy.max, (unsigned int)STOCK_KHZ);
		up_write(&policy->rwsem);
		cpufreq_cpu_put(policy);
		dev_pm_opp_remove(cpu_dev, added_hz);
		return ret;
	}
	cpufreq_update_policy(0);
	schedule_delayed_work(&poll_work, msecs_to_jiffies(POLL_MS));
	pr_info("clara_oc: top speed %u kHz at %u uV\n", khz, uv);
	return 0;
}

static void __exit clara_opp_exit(void)
{
	struct cpufreq_policy *policy;
	int tries;

	cancel_delayed_work_sync(&poll_work);
	/* Step down through the six-row table first, so cur stays in a table. */
	leaving = true;
	for (tries = 0; tries < 3; tries++) {
		cpufreq_update_policy(0);
		policy = cpufreq_cpu_get(0);
		if (!policy)
			break;
		if (policy->cur <= STOCK_KHZ) {
			cpufreq_cpu_put(policy);
			break;
		}
		cpufreq_cpu_put(policy);
	}
	cpufreq_unregister_notifier(&policy_nb, CPUFREQ_POLICY_NOTIFIER);
	policy = cpufreq_cpu_get(0);
	if (policy) {
		down_write(&policy->rwsem);
		policy->freq_table = stock_table;
		policy->cpuinfo.max_freq = STOCK_KHZ;
		policy->user_policy.max = min(policy->user_policy.max, (unsigned int)STOCK_KHZ);
		up_write(&policy->rwsem);
		pr_info("clara_oc: stock table restored, %u kHz, PLL %lu Hz\n",
			policy->cur, clk_get_rate(policy->clk));
		cpufreq_cpu_put(policy);
	}
	cpufreq_update_policy(0);
	dev_pm_opp_remove(get_cpu_device(0), added_hz);
}

module_init(clara_opp_init);
module_exit(clara_opp_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Clara BW 4.46.23852 overclock as a normal CPU frequency step");
