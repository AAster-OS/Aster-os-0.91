bits 32

MBALIGN  equ 1 << 0
MEMINFO  equ 1 << 1
VIDEO    equ 1 << 2
FLAGS    equ MBALIGN | MEMINFO | VIDEO
MAGIC    equ 0x1BADB002
CHECKSUM equ -(MAGIC + FLAGS)

section .multiboot
align 4
    dd MAGIC
    dd FLAGS
    dd CHECKSUM
    dd 0, 0, 0, 0, 0           
    dd 0                       
    dd 1024                    
    dd 768                     
    dd 32                      

section .text
global _start
extern kmain

_start:
    cli
    mov esp, stack_top
    push ebx                   
    push eax                   
    call kmain
.hang:
    cli
    hlt
    jmp .hang

section .bss
align 16
stack_bottom: resb 32768
stack_top:

section .note.GNU-stack noalloc noexec nowrite progbits
