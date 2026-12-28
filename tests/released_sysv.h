/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BOOT_TEST_SYSV_H
#define BOOT_TEST_SYSV_H
/* Test inputs only. Never infer a historic producer from an ambiguous signature. */
static unsigned media_variant(const char *id)
{
    const char *value=getenv("BOOT_TEST_FORMAT_VARIANT");
    if (!value) return 0;
    char *end=NULL;
    unsigned long n=strtoul(value,&end,10);
    if (!strcmp(id,"hfsplus") && (!strcmp(value,"5j") ||
        !strcmp(value,"5f") || !strcmp(value,"5jf")))return 5;
    if (!end || *end ||
        !((!strcmp(id,"hfsplus") && (n==4 || n==5)) ||
          (!strcmp(id,"qnx6") && (n==2 || (n>=4 && n<=9))) ||
          ((!strcmp(id,"minix1")||!strcmp(id,"minix2")) && n==30) ||
          (!strcmp(id,"cpm") && (n==2 || n==5 || n==6)) ||
          (!strcmp(id,"ofs") && (n==2 || n==4 || n==6)) ||
          (!strcmp(id,"ffs") && (n==3 || n==5 || n==7)) ||
          (!strcmp(id,"pfs3") && n==2) ||
          (!strcmp(id,"vmfs") && n==5))) exit(2);
    return (unsigned)n;
}
/* Formatting selectors can encode block geometry or timestamp records
 * that do not change the probe identity. The reader checks both. */
static unsigned media_probe_id(const char *id,unsigned n)
{
    if(!strcmp(id,"qnx6"))return n==2?2:1+n%2;
    if(!strcmp(id,"minix1"))return 1;
    if(!strcmp(id,"minix2"))return 2;
    if(!strcmp(id,"cpm"))return n==5?1:2;
    return n;
}
static unsigned media_block_bytes(const char *id,unsigned n)
{
    if(!strcmp(id,"qnx6"))return n==2?4096:512u<<((n-4)/2);
    if(!strcmp(id,"minix1")||!strcmp(id,"minix2"))return 1024;
    if(!strcmp(id,"cpm"))return n==5?1024:2048;
    return 0;
}
static unsigned sysv_selector(const char *id)
{
    const char *value=getenv("BOOT_TEST_SYSV_SELECTOR");
    if (!value) return 0;
    char *end=NULL;
    unsigned long n=strtoul(value,&end,10);
    if (strcmp(id,"sysv") || !end || *end || !n || n>32) exit(2);
    return (unsigned)n;
}
static uint32_t sysv_probe_id(unsigned selector)
{
    const uint32_t probes[33]={
        0,1,2,3,4,1,2,3,4,1,2,3,4,5,6,7,8,9,10,16,17,18,19,
        10,11,11,10,11,12,14,20,20,20
    };
    return probes[selector];
}
static void sysv_options(IfsFsHostRuntimeV2 *host,unsigned selector)
{
    const char *option=selector==19?"pdp-s5-stateless":selector==21?"xenix-v7-le":
                       selector==22?"xenix-v7-be":NULL;
    if(!option)return;
#ifdef IFS_FS_HOST_V2_OPTIONS_BYTES
    host->options_format_id="sysv";
    host->options_data=option;
    host->options_bytes=(uint32_t)strlen(option);
#else
    (void)host;
    fputs("These images need Common V2 host options\n",stderr);
    exit(2);
#endif
}
#endif
