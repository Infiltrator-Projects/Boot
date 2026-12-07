#include "../src/core/common_v2_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv)
{
    FILE *fp;long n;unsigned char *p;size_t elf,sn;const void *sig;uint8_t hash[32];
    assert(argc==2);fp=fopen(argv[1],"rb");assert(fp);
    assert(!fseek(fp,0,SEEK_END));n=ftell(fp);assert(n>0);rewind(fp);
    p=malloc((size_t)n);assert(p&&fread(p,1,(size_t)n,fp)==(size_t)n);fclose(fp);
    assert(boot_v2_split_signature(p,(size_t)n,&elf,&sig,&sn)==1);
    boot_v2_sha256(p,elf,hash);assert(!boot_v2_signature_matches(sig,sn,hash));
    p[0]^=1;boot_v2_sha256(p,elf,hash);assert(boot_v2_signature_matches(sig,sn,hash));p[0]^=1;
    boot_v2_sha256(p,elf,hash);((unsigned char *)sig)[544]^=1;
    assert(boot_v2_signature_matches(sig,sn,hash));((unsigned char *)sig)[544]^=1;
    p[n-1]=255;assert(boot_v2_split_signature(p,(size_t)n,&elf,&sig,&sn)<0);
    free(p);puts("Signed ELF envelope binding PASS");return 0;
}
