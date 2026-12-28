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
    if (!end || *end ||
        !((!strcmp(id,"ofs") && (n==2 || n==4 || n==6)) ||
          (!strcmp(id,"ffs") && (n==3 || n==5 || n==7)) ||
          (!strcmp(id,"pfs3") && n==2) ||
          (!strcmp(id,"vmfs") && n==5))) exit(2);
    return (unsigned)n;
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
