Clara BW overclock (firmware 4.46.23852 only)

enabled      Its presence switches the overclock on. Its content is the top speed in kHz.
             Delete it, then restart the reader, to go back to stock.
clara_opp.ko The kernel module. It adds the top speed as a normal CPU step, so the CPU
             still drops to 600 MHz when idle. Above 60 C it limits the CPU to 1 GHz
             until it cools below 55 C.
start.sh     Run by KOReader's patch 2-clara-oc.lua 30 s after KOReader starts.
strikes      Starts that have not yet reached ten minutes with the module loaded.
             At three, start.sh renames "enabled" and stops loading the module.
log.txt      One line per start.

Nothing here changes the system partition. Without KOReader starting, nothing loads.
