#include "kernel.h"

                                             
struct gdt_entry { u16 limit_lo, base_lo; u8 base_mid, access, gran, base_hi; } __attribute__((packed));
struct gdt_ptr   { u16 limit; u32 base; } __attribute__((packed));

static struct gdt_entry gdt[3];
static struct gdt_ptr gdtp;

static void gdt_set(int i, u32 base, u32 limit, u8 access, u8 gran) {
    gdt[i].base_lo  = base & 0xFFFF;
    gdt[i].base_mid = (base >> 16) & 0xFF;
    gdt[i].base_hi  = (base >> 24) & 0xFF;
    gdt[i].limit_lo = limit & 0xFFFF;
    gdt[i].gran     = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    gdt[i].access   = access;
}

void gdt_init(void) {
    gdt_set(0, 0, 0, 0, 0);
    gdt_set(1, 0, 0xFFFFFFFF, 0x9A, 0xCF);                   
    gdt_set(2, 0, 0xFFFFFFFF, 0x92, 0xCF);                      
    gdtp.limit = sizeof(gdt) - 1;
    gdtp.base  = (u32)&gdt;
    __asm__ volatile(
        "lgdt %0\n"
        "mov $0x10, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        "mov %%ax, %%ss\n"
        "ljmp $0x08, $1f\n"
        "1:\n"
        :: "m"(gdtp) : "ax", "memory");
}

                                             
struct idt_entry { u16 base_lo, sel; u8 zero, flags; u16 base_hi; } __attribute__((packed));
struct idt_ptr   { u16 limit; u32 base; } __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr idtp;
extern void *isr_stub_table[];

static void idt_set(int n, u32 base) {
    idt[n].base_lo = base & 0xFFFF;
    idt[n].base_hi = (base >> 16) & 0xFFFF;
    idt[n].sel     = 0x08;
    idt[n].zero    = 0;
    idt[n].flags   = 0x8E;                                               
}

static void pic_remap(void) {
    outb(0x20, 0x11); outb(0xA0, 0x11);
    outb(0x21, 0x20); outb(0xA1, 0x28);                                              
    outb(0x21, 0x04); outb(0xA1, 0x02);
    outb(0x21, 0x01); outb(0xA1, 0x01);
    outb(0x21, 0xF8);                                                                     
    outb(0xA1, 0xEF);                                      
}

void idt_init(void) {
    for (int i = 0; i < 48; i++) idt_set(i, (u32)isr_stub_table[i]);
    idtp.limit = sizeof(idt) - 1;
    idtp.base  = (u32)&idt;
    pic_remap();
    __asm__ volatile("lidt %0" :: "m"(idtp));
}

                                                   
static void (*irq_handlers[16])(regs_t *);

void irq_install_handler(int irq, void (*h)(regs_t *)) { irq_handlers[irq] = h; }

static const char *exc_names[32] = {
    "Division By Zero", "Debug", "Non Maskable Interrupt", "Breakpoint",
    "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",
    "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",
    "x87 FPU Error", "Alignment Check", "Machine Check", "SIMD FP Exception",
    "Virtualization", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection", "VMM Communication", "Security Exception", "Reserved"
};

void isr_handler(regs_t *r) {
    if (r->int_no < 32) {
        u32 cr2 = 0;
        if (r->int_no == 14) __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        char l2[96], l3[96];
        ksnprintf(l2, sizeof(l2), "%s (%u)", exc_names[r->int_no], r->int_no);
        if (r->int_no == 14)
            ksnprintf(l3, sizeof(l3), "EIP=%p  ERR=%x  ADDR=%p", r->eip, r->err_code, cr2);
        else
            ksnprintf(l3, sizeof(l3), "EIP=%p  ERR=%x", r->eip, r->err_code);

        if (gfx_ready) {
            gfx_panic(tr(G_PANIC_TITLE), l2, l3);
        } else {
            kprintf("\n*** KERNEL PANIC: %s ***\n%s\n", l2, l3);
        }
        for (;;) __asm__ volatile("cli; hlt");
    }

    int irq = r->int_no - 32;
    if (irq >= 8) outb(0xA0, 0x20);
    outb(0x20, 0x20);
    if (irq_handlers[irq]) irq_handlers[irq](r);
}
