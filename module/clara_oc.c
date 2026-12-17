// SPDX-License-Identifier: GPL-2.0
/*
 * Experimental CPU overclock for the Kobo Clara BW (N365) on firmware
 * 4.46.23852 only. Nothing is written to storage: a reboot restores stock.
 *
 * Adds one Clara Colour operating point and asks the stock MediaTek driver
 * to switch to it, so the driver's own voltage sequencing and intermediate
 * clock are used. Requires the userspace governor at 1 GHz. Any later policy
 * update (thermal step, governor change, limit write) or rmmod returns the
 * CPU to 1 GHz through the normal CPUFreq path.
 */
#include <linux/module.h>
#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/pm_opp.h>
#include <linux/clk.h>
#include <linux/kallsyms.h>
#include <linux/string.h>
#include <linux/notifier.h>
#include <linux/printk.h>

#define STOCK_KHZ 1000000
#define STOCK_ROWS 5
/* mtk_cpufreq_set_target in the 4.46.23852 kernel (e5649aba8). */
#define TARGET_ADDR 0xc0479ae4UL

static unsigned int khz = 1133000;
module_param(khz, uint, 0444);
MODULE_PARM_DESC(khz, "Target kHz from 1050000 to 1400000");

/*
 * Clara Colour device-tree points from the same 4.46.23852 release, with the
 * stock top point. Speeds between them get a linearly interpolated voltage,
 * rounded up to the 6.25 mV regulator step.
 */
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

static unsigned int trace;
module_param(trace, uint, 0444);
MODULE_PARM_DESC(trace, "1: log a call stack when a policy update or transition ends the overclock");

static int oc_transition(struct notifier_block *nb, unsigned long val, void *data)
{
	struct cpufreq_freqs *f = data;

	if (val == CPUFREQ_PRECHANGE && f->old == khz && f->new != khz) {
		pr_info("clara_oc: leaving %u kHz for %u kHz\n", f->old, f->new);
		dump_stack();
	}
	return NOTIFY_OK;
}

static int oc_policy(struct notifier_block *nb, unsigned long val, void *data)
{
	struct cpufreq_policy *pol = data;

	if (val == CPUFREQ_ADJUST) {
		pr_info("clara_oc: policy update %u-%u kHz\n", pol->min, pol->max);
		dump_stack();
	}
	return NOTIFY_OK;
}

static struct notifier_block transition_nb = { .notifier_call = oc_transition };
static struct notifier_block policy_nb = { .notifier_call = oc_policy };
static bool tracing;

typedef int (*target_fn)(struct cpufreq_policy *, unsigned int);
static struct cpufreq_frequency_table table[STOCK_ROWS + 2];
static struct cpufreq_policy shadow;
static unsigned long added_hz;

static int __init clara_oc_init(void)
{
	struct device *cpu_dev = get_cpu_device(0);
	struct cpufreq_policy *policy;
	struct cpufreq_freqs freqs = {};
	const char *driver = cpufreq_get_current_driver();
	target_fn target;
	unsigned int uv = 0, i;
	int ret;

	uv = voltage_for(khz);
	if (!uv)
		return -EINVAL;
	if (!cpu_dev || !driver || strcmp(driver, "mtk-cpufreq"))
		return -ENODEV;
	target = (target_fn)kallsyms_lookup_name("mtk_cpufreq_set_target");
	if ((unsigned long)target != TARGET_ADDR) {
		pr_err("clara_oc: unexpected kernel build\n");
		return -ENODEV;
	}
	policy = cpufreq_cpu_get(0);
	if (!policy)
		return -ENODEV;

	down_write(&policy->rwsem);
	ret = -EBUSY;
	if (!policy->governor || strcmp(policy->governor->name, "userspace") ||
	    policy->cur != STOCK_KHZ || policy->max != STOCK_KHZ ||
	    !policy->freq_table) {
		pr_err("clara_oc: set the userspace governor at %u kHz first\n",
		       STOCK_KHZ);
		goto unlock;
	}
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

	/* A private copy: the live policy and its table are never changed. */
	memcpy(table, policy->freq_table, STOCK_ROWS * sizeof(*table));
	table[STOCK_ROWS].driver_data = STOCK_ROWS;
	table[STOCK_ROWS].frequency = khz;
	table[STOCK_ROWS + 1].frequency = CPUFREQ_TABLE_END;
	memcpy(&shadow, policy, sizeof(shadow));
	shadow.freq_table = table;

	freqs.old = policy->cur;
	freqs.new = khz;
	cpufreq_freq_transition_begin(policy, &freqs);
	ret = target(&shadow, STOCK_ROWS);
	cpufreq_freq_transition_end(policy, &freqs, ret);
	if (ret) {
		dev_pm_opp_remove(cpu_dev, added_hz);
		added_hz = 0;
	}
unlock:
	up_write(&policy->rwsem);
	if (!ret)
		pr_info("clara_oc: %u kHz at %u uV, PLL %lu Hz\n", khz, uv,
			clk_get_rate(policy->clk));
	cpufreq_cpu_put(policy);
	if (!ret && trace &&
	    !cpufreq_register_notifier(&transition_nb, CPUFREQ_TRANSITION_NOTIFIER)) {
		if (cpufreq_register_notifier(&policy_nb, CPUFREQ_POLICY_NOTIFIER))
			cpufreq_unregister_notifier(&transition_nb, CPUFREQ_TRANSITION_NOTIFIER);
		else
			tracing = true;
	}
	return ret;
}

static void __exit clara_oc_exit(void)
{
	struct cpufreq_policy *policy;
	int ret = 0, tries;

	if (tracing) {
		cpufreq_unregister_notifier(&policy_nb, CPUFREQ_POLICY_NOTIFIER);
		cpufreq_unregister_notifier(&transition_nb, CPUFREQ_TRANSITION_NOTIFIER);
	}
	policy = cpufreq_cpu_get(0);

	if (policy) {
		down_write(&policy->rwsem);
		for (tries = 0; tries < 3 && policy->cur > policy->max; tries++)
			ret = __cpufreq_driver_target(policy, policy->max,
						      CPUFREQ_RELATION_H);
		up_write(&policy->rwsem);
		pr_info("clara_oc: back to %u kHz (%d), PLL %lu Hz\n",
			policy->cur, ret, clk_get_rate(policy->clk));
		cpufreq_cpu_put(policy);
	}
	if (added_hz)
		dev_pm_opp_remove(get_cpu_device(0), added_hz);
}

module_init(clara_oc_init);
module_exit(clara_oc_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Experimental Clara BW 4.46.23852 overclock");
