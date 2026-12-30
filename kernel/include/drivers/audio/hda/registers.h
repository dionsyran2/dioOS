#pragma once

#define HDA_REG_GCAP        0x00 /* Global Capabilities (Size: 2) */
#define HDA_REG_VMIN        0x02 /* Minor Version (Size: 1) */
#define HDA_REG_VMAJ        0x03 /* Major Version (Size: 1) */
#define HDA_REG_OUTPAY      0x04 /* Output Payload Capability (Size: 2) */
#define HDA_REG_INPAY       0x06 /* Input Payload Capability (Size: 2) */
#define HDA_REG_GCTL        0x08 /* Global Control (Size: 4) */
#define HDA_REG_WAKEEN      0x0C /* Wake Enable (Size: 2) */
#define HDA_REG_STATESTS    0x0E /* Wake Status (Size: 2) */
#define HDA_REG_GSTS        0x10 /* Global Status (Size: 2) */
#define HDA_REG_OUTSTRMPAY  0x18 /* Output Stream Payload Capability (Size 2) */
#define HDA_REG_INSTRMPAY   0x1A /* Input Stream Payload Capability (Size 2) */
#define HDA_REG_INTCTL      0x20 /* Interrupt Control (Size 4) */
#define HDA_REG_INTSTS      0x24 /* Interrupt Status (Size 4) */
#define HDA_REG_WALCLK      0x30 /* Wall Counter Clock (Size 4) */
#define HDA_REG_SSYNC       0x38 /* Stream Syncronisation (Size 4) */
#define HDA_REG_CORBLBASE   0x40 /* CORB Lower Base Address (Size 4) */
#define HDA_REG_CORBUBASE   0x44 /* CORB Upper Base Address (Size 4) */
#define HDA_REG_CORBWP      0x48 /* CORB Write Pointer (Size 2) */
#define HDA_REG_CORBRP      0x4A /* CORB Read Pointer (Size 2) */
#define HDA_REG_CORBCTL     0x4C /* CORB Control (Size 1) */
#define HDA_REG_CORBSTS     0x4D /* CORB Status (Size 1) */
#define HDA_REG_CORBSIZE    0x4E /* CORB Size (Size 1) */
#define HDA_REG_RIRBLBASE   0x50 /* RIRB Lower Base Address (Size 4) */
#define HDA_REG_RIRBUBASE   0x54 /* RIRB Upper Base Address (Size 4) */
#define HDA_REG_RIRBWP      0x58 /* RIRB Write Pointer (Size 2) */
#define HDA_REG_RINTCNT     0x5A /* Response Interrupt Counter (Size 2) */
#define HDA_REG_RIRBCTL     0x5C /* RIRB Control (Size 1) */
#define HDA_REG_RIRBSTS     0x5D /* RIRB Status (Size 1) */
#define HDA_REG_RIRBSIZE    0x5E /* RIRB Size (Size 1) */
#define HDA_REG_ICOI        0x60 /* Immediate Command Output Interface (Size 4) */
#define HDA_REG_ICII        0x64 /* Immediate Command Input Interface (Size 4) */
#define HDA_REG_ICIS        0x68 /* Immediate Command Status (Size 4) */
#define HDA_REG_DPIBLBASE   0x70 /* DMA Position Buffer Lower Base (Size 4) */
#define HDA_REG_DPIBUBASE   0x74 /* DMA Position Buffer Upper Base (Size 4) */


#define HDA_REG_SDnCTL(stream)      (0x80 + (0x20 * stream)) /* Input Stream Descriptor x Control (Size 2) */
#define HDA_REG_SDnSTS(stream)      (0x83 + (0x20 * stream)) /* ISDx Status (Size 1) */
#define HDA_REG_SDnLPIB(stream)     (0x84 + (0x20 * stream)) /* ISDx Link Position in Current Buffer (Size 4) */
#define HDA_REG_SDnCBL(stream)      (0x88 + (0x20 * stream)) /* ISDx Cyclic Buffer Length (Size 4) */
#define HDA_REG_SDnLVI(stream)      (0x8C + (0x20 * stream)) /* ISDx Last Valid Index (Size 4) */
#define HDA_REG_SDnFIFOS(stream)    (0x90 + (0x20 * stream)) /* ISDx FIFO Size (Size 2) */
#define HDA_REG_SDnFMT(stream)      (0x92 + (0x20 * stream)) /* ISDx Format (Size 2) */
#define HDA_REG_SDnBDPL(stream)     (0x98 + (0x20 * stream)) /* ISDx Buffer Descriptor List Pointer - Lower (Size 4) */
#define HDA_REG_SDnBDPU(stream)     (0x9C + (0x20 * stream)) /* ISDx Buffer Descriptor List Pointer - Upper (Size 4) */

#define HDA_REG_WALCLKA         0x2030 /* Wall Clock Counter Alias (Size: 4) */
#define HDA_REG_SDnLPIBA(stream)        (0x2084 + (0x4 * stream)) // Stream Descriptor x Link Position in Current Buffer




#define HDA_BIT_GCTL_CRST       (1 << 0)
#define HDA_BIT_GCTL_FCNTRL     (1 << 1)
#define HDA_BIT_GCTL_UNSOL      (1 << 8)

#define HDA_BIT_CORBCTL_CMEIE   (1 << 0)
#define HDA_BIT_CORBCTL_CORBRUN (1 << 1)

#define HDA_BIT_CORBRP_CORBRPRST (1 << 15)


#define HDA_BIT_RIRBCTL_RIRBOIC     (1 << 2)
#define HDA_BIT_RIRBCTL_RIRBDMAEN   (1 << 1)
#define HDA_BIT_RIRBCTL_RINTCTL     (1 << 0)

#define HDA_BIT_RIRBSTS_RINTFL      (1 << 0)
#define HDA_BIT_RIRBSTS_RIRBOIS     (1 << 2)

#define HDA_BIT_RIRBWP_RIRBWPRST    (1 << 15)

#define HDA_BIT_INTCTL_SIE(stream)  (1 << stream)
#define HDA_BIT_INTCTL_CIE          (1 << 30)
#define HDA_BIT_INTCTL_GIE          (1 << 31)

#define HDA_BIT_INTSTS_GIS          (1 << 31)
#define HDA_BIT_INTSTS_CIS          (1 << 30)
#define HDA_BIT_INTSTS_SIS(stream)  (1 << stream)