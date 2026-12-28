/* SPDX-License-Identifier: GPL-3.0-or-later
 * Minimal x86-64 guest for verifying the firmware handoff on small media.
 * A successful return to the BOOT menu is never a pass. Only emit the
 * marker after ExitBootServices, and terminate via QEMU's debug-exit port.
 * This tests firmware handoff, not a full distribution kernel or root mount.
 */
#include <efi.h>
#include <efilib.h>
static inline void send(UINT16 port,UINT8 value)
{
    __asm__ volatile("outb %0,%1"::"a"(value),"Nd"(port));
}
static inline UINT8 receive(UINT16 port)
{
    UINT8 v;
    __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(port));
    return v;
}
static __attribute__((noreturn)) void handoff(void)
{
    __asm__ volatile("cli":::"memory");
    const char *p="\r\nKERNEL_RECEIVED_UEFI_MEMORY_MAP_AND_EXITED_BOOT_SERVICES\r\n";
    while(*p){
        while(!(receive(0x3fd)&0x20))__asm__ volatile("pause");
        send(0x3f8,(UINT8)*p++);
    }
    while(!(receive(0x3fd)&0x40))__asm__ volatile("pause");
    send(0xf4,16);
    for(;;)__asm__ volatile("hlt");
}
EFI_STATUS efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *system)
{
    EFI_STATUS s;
    EFI_MEMORY_DESCRIPTOR *map=NULL;
    UINTN n=0,key=0,stride=0,capacity;
    UINT32 version=0;
    InitializeLib(image,system);
    s=uefi_call_wrapper(BS->GetMemoryMap,5,&n,map,&key,&stride,&version);
    if(s!=EFI_BUFFER_TOO_SMALL||!stride||!n||n>(UINTN)-1-65536)return EFI_LOAD_ERROR;
    capacity=n+65536;
    map=AllocatePool(capacity);
    if(!map)return EFI_OUT_OF_RESOURCES;
    do{
        n=capacity;
        s=uefi_call_wrapper(BS->GetMemoryMap,5,&n,map,&key,&stride,&version);
        if(EFI_ERROR(s)||!n||stride<sizeof(*map)||n%stride)return EFI_LOAD_ERROR;
        s=uefi_call_wrapper(BS->ExitBootServices,2,image,key);
        if(s==EFI_SUCCESS)handoff();
    }while(s==EFI_INVALID_PARAMETER);
    return s;
}
