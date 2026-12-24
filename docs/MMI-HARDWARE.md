# Hardware of this MMI (Audi A8 D4, MMI 3G+ HN+R, software K0942_4)

Read from the unit's own logs over SSH on 2026-12-22, unless marked otherwise. Serial numbers left out on purpose.

| Part | What | Source |
|---|---|---|
| Processor | Renesas SH7785 (SH-4A), one core, **792 MHz**, with floating point, 32 bit | system log |
| Memory (RAM) | **476 MB** for the system (sold as 512 MB: the rest is reserved, about 36 MB of it for navigation data). About 90 to 110 MB free with everything running | system log |
| Graphics | NVIDIA chip 10de:0187 on PCI (GeForce4 generation), 2D and OpenGL ES | PCI list; the generation is from the number |
| Video chip | Texas Instruments DM642 on PCI (104c:9065): decodes video, up to 720 x 576 | PCI list, firmware |
| Extra logic chip | Xilinx FPGA (10ee:9411), two functions: MOST bus and other car interfaces | PCI list, driver log |
| Hard disk | Toshiba MK6050GAC, 2.5 inch, **60 GB**, automotive type | disk driver |
| Flash | about 12 + 38 + 29 MB in the parts we know (extended, system, settings), more for the start system and phone data | mount list |
| DVD drive | Fujitsu Ten DV-04 | disk driver |
| Screen | 800 x 480, LVDS | start settings |
| USB | NXP ISP1562 family, USB 2.0 (high speed), reached through the AMI port | PCI list |
| SD cards | 2 slots | driver |
| Mobile phone modem | Telit (USB 1bc7:1003), 3G | USB log |
| Wi-Fi | Marvell 88W8688, 2.4 GHz only (802.11 b/g), as hotspot | firmware files |
| Bluetooth | built in: calls, music, track info | in use; chip not identified |
| Car network | MOST bus (sound, instrument cluster), CAN through the car interface | system log |
| Apple chip | not confirmed: only iPod/iPhone software was found, not the authentication chip itself | firmware files |
| Operating system | QNX 6.3.2, IBM J9 Java for the menus | system log |

## In everyday terms
* One core at 792 MHz without the special instructions phones have for video. Android Auto's picture is decoded by this processor:
  measured with a moving map: about 20 ms to decode and 8 ms to draw. At 30 pictures/s only 33 ms are available,
  and Audi's own programs need their share too. That is where the lag comes from.
* RAM and disk are not the limit.
