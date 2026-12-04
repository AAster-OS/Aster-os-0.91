#include "kernel.h"

                                                           
                                                              
                                                                

static u32 pci_read32(int bus, int dev, int fn, int reg) {
    outl(0xCF8, 0x80000000u | ((u32)bus<<16) | ((u32)dev<<11) | ((u32)fn<<8) | (reg & 0xFC));
    return inl(0xCFC);
}

static const char *pci_class_name(u8 cls, u8 sub) {
    switch (cls) {
    case 0x01: return "Хранилище (диск/SATA)";
    case 0x02:
        if (sub == 0x00) return "Сеть: Ethernet";
        if (sub == 0x80) return "Сеть: другое (часто Wi-Fi)";
        return "Сетевой контроллер";
    case 0x03: return "Видео";
    case 0x04: return "Аудио";
    case 0x06: return "Мост (PCI bridge)";
    case 0x0C:
        if (sub == 0x03) return "USB контроллер";
        if (sub == 0x05) return "SMBus";
        return "Serial Bus контроллер";
    default: return "Другое";
    }
}

static const char *usb_progif_name(u8 progif) {
    switch (progif) {
    case 0x00: return "UHCI (USB 1.1)";
    case 0x10: return "OHCI (USB 1.1)";
    case 0x20: return "EHCI (USB 2.0)";
    case 0x30: return "xHCI (USB 3.0)";
    default:   return "неизвестный тип";
    }
}

void pci_scan_print(void) {
    kprintf("Bus Dev Fn  Vendor:Device  Class              Описание\n");
    kprintf("--------------------------------------------------------------\n");
    int found = 0, lines = 2;
    for (int bus = 0; bus < 256; bus++) {
        for (int dev = 0; dev < 32; dev++) {
            for (int fn = 0; fn < 8; fn++) {
                u32 id = pci_read32(bus, dev, fn, 0);
                if (id == 0xFFFFFFFFu) { if (!fn) break; continue; }
                u32 clsreg = pci_read32(bus, dev, fn, 8);
                u8 progif = (clsreg >> 8) & 0xFF;
                u8 sub    = (clsreg >> 16) & 0xFF;
                u8 cls    = (clsreg >> 24) & 0xFF;

                kprintf("%d   %d   %d   %04x:%04x      %02x:%02x:%02x  %s",
                        bus, dev, fn, id & 0xFFFF, (id>>16)&0xFFFF,
                        cls, sub, progif, pci_class_name(cls, sub));
                if (cls == 0x0C && sub == 0x03)
                    kprintf(" [%s]", usb_progif_name(progif));
                kprintf("\n");
                found++; lines++;
                                                                         
                                                                          
                                                                         
                                                                       
                                                                        
            }
        }
    }
    if (!found) kprintf("PCI-устройства не найдены (странно).\n");
    kprintf("\nВсего устройств: %d\n", found);
}
