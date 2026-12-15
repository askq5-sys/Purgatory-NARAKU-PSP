	.set noreorder

#include "pspstub.s"

	STUB_START "NarakuLed",0x40090000,0x00010005
	STUB_FUNC  0xA845BDE6,naraku_led_set
	STUB_END
