# Usage with Vitis IDE:
# In Vitis IDE create a Single Application Debug launch configuration,
# change the debug type to 'Attach to running target' and provide this 
# tcl script in 'Execute Script' option.
# Path of this script: /home/phuc/HW_SWlab2/vitis_/interrupt_counter_system/_ide/scripts/debugger_interrupt_counter-emulation.tcl
# 
# 
# Usage with xsct:
# To debug using xsct, launch xsct and run below command
# source /home/phuc/HW_SWlab2/vitis_/interrupt_counter_system/_ide/scripts/debugger_interrupt_counter-emulation.tcl
# 
connect -url tcp:localhost:4351
targets 3
dow /home/phuc/HW_SWlab2/vitis_/interrupt_counter/Debug/interrupt_counter.elf
targets 3
con
