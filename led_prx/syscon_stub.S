	.set noreorder
#include "pspimport.s"
	/* sceSyscon_driver: not in the SDK's libraries. The NID is the old
	 * firmware's; custom firmware resolves it for the running firmware. */
	IMPORT_START "sceSyscon_driver",0x00010000
	IMPORT_FUNC  "sceSyscon_driver",0x18BFBE65,sceSysconCtrlLED
