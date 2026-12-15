/* naraku_led.prx: a kernel module that lets the game switch the PSP's
 * green Power light (it beats with Enri's heart during a chase).
 *
 * The lights belong to the system controller and only kernel code may
 * switch them, so the game loads this module at start (on custom firmware)
 * and calls naraku_led_set() through a syscall export. If the module does
 * not load, the game simply never calls it.
 */
#include <pspkernel.h>
#include <pspsdk.h>

PSP_MODULE_INFO("NarakuLed", PSP_MODULE_KERNEL, 1, 1);
PSP_MAIN_THREAD_ATTR(0);

#define LED_POWER 2

int sceSysconCtrlLED(int led, int state);   /* syscon_stub.S */

/* Power light on (1) or off (0). Returns the system's result. */
int naraku_led_set(int on)
{
    int k1 = pspSdkSetK1(0);
    int ret = sceSysconCtrlLED(LED_POWER, on ? 1 : 0);
    pspSdkSetK1(k1);
    return ret;
}

int module_start(SceSize args, void *argp) { (void)args; (void)argp; return 0; }
int module_stop(SceSize args, void *argp)
{
    (void)args; (void)argp;
    sceSysconCtrlLED(LED_POWER, 1);
    return 0;
}
