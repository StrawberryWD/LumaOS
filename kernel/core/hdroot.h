/* kernel/core/hdroot.h - DAY90: boot an INSTALLED LumaOS (hard disk written by the installer, doc/installer-spec.md).
 * hdroot_init(): not booted from CD, MBR has an active partition of type 0x4C, LBA 1030 holds the install record "LINST1"
 * whose partition start matches  ->  mount the LMFS partition as "HD0" (becomes the root), load the font and config from it.
 * Returns 0 = installed system mounted (kmain then skips the fixture self-tests, which would overwrite the volume!),
 * -1 = not an installed disk (the old development HD image keeps working exactly as before). */
#ifndef LUMA_HDROOT_H
#define LUMA_HDROOT_H
#include <stdint.h>
#define INSTALL_REC_LBA   1030
#define INSTALL_REC_MAGIC "LINST1"
int hdroot_init(void);
int hdroot_installed(void);
#endif
