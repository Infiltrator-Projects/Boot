/*
 * BOOT / Theme rendering
 *
 * Composes the images selected by boot.conf using PNG/JPEG decoders. Missing
 * image assets must leave a usable plain or configured fallback.
 *
 * The background cache is module-owned and borrowed by its callers;
 * selection plates and temporary composition surfaces are caller-owned.
 */

#include "global.h"
#include "boot_ui.h"
#include "boot_ui.h"
#include "boot_services.h"
#include "boot_services.h"


static EG_IMAGE *CachedBackground;
static UINTN CachedWidth, CachedHeight;

/* All visual assets are configured in boot.conf; no filename is compiled
 * into BOOT. The special value "none" disables an image without affecting
 * discovery, OS selection, or firmware handoff. */
static CHAR16 *themeImage(CHAR16 *configured) {
    return (configured && !MyStriCmp(configured, L"none")) ? configured : NULL;
}

/* Return a borrowed, resolution-matched background, or NULL for fallback.
 * Rebuilding the cache invalidates an earlier borrowed image.
 */
EG_IMAGE *BootThemeBackground(UINTN width, UINTN height) {
    EG_IMAGE *loaded = NULL, *resized = NULL;
    CHAR16 *path = themeImage(GlobalConfig.ThemeBackgroundFileName);
    EG_PIXEL plain = {8, 11, 5, 0};

    if (!width || !height || width > 8192 || height > 8192) return NULL;
    /* Without any theme directives the original banner/graphics path remains
     * available, preserving existing boot.conf behaviour. */
    if (!GlobalConfig.ThemeBackgroundFileName &&
        !GlobalConfig.ThemeLogoFileName &&
        !GlobalConfig.ThemeMarkFileName &&
        !GlobalConfig.ThemeUnderlineFileName)
        return NULL;
    if (CachedBackground && width == CachedWidth && height == CachedHeight)
        return CachedBackground;

    if (path && SelfDir)
        loaded = egLoadImage(SelfDir, path, FALSE);
    if (loaded) {
        if (loaded->Width > 1 && loaded->Height > 1)
            resized = egScaleImage(loaded, width, height);
        egFreeImage(loaded);
    }
    /* Missing or disabled PNGs are not fatal. A plain canvas also lets the
     * remaining configured logo/text render when no wallpaper is supplied. */
    if (!resized) {
        resized = egCreateFilledImage(width, height, FALSE, &plain);
        if (resized)
            LOG(1, LOG_LINE_NORMAL, L"BOOT plain background selected");
    } else {
        LOG(1, LOG_LINE_NORMAL, L"BOOT configured PNG/JPEG background loaded");
    }
    if (!resized) return NULL;
    egFreeImage(CachedBackground);
    CachedBackground = resized;
    CachedWidth = width;
    CachedHeight = height;
    return CachedBackground;
}

/* Decode a configured mark/underline PNG. No vector paths or external
 * graphics converters participate in drawing these theme resources. */
static EG_IMAGE *loadWordmarkPng(CHAR16 *path, UINTN width, UINTN height) {
    EG_IMAGE *source, *scaled;
    if (!path || !SelfDir || width < 2 || height < 2) return NULL;
    source = egLoadImage(SelfDir, path, TRUE);
    if (!source) return NULL;
    if (source->Width < 2 || source->Height < 2) {
        egFreeImage(source);
        return NULL;
    }
    scaled = egScaleImage(source, width, height);
    egFreeImage(source);
    return scaled;
}

/*
 * theme_logo is an optional complete user PNG and needs no TrueType title.
 * Without it the configured PNG mark and underline surround live BOOT text.
 * Missing image components are simply skipped, not required by the runtime.
 */
UINTN BootThemeDrawWordmark(EG_IMAGE *background) {
    EG_IMAGE *letters, *region, *bars = NULL, *wave = NULL;
    CHAR16 *path;
    EG_PIXEL clear = {0, 0, 0, 0};
    UINTN size, wordWidth, slashWidth, slashHeight, waveWidth, waveHeight;
    UINTN gap, plateWidth, plateHeight, left, top, x, y;

    if (!background || background->Width < 400 || background->Height < 300)
        return 0;

    /* An explicitly disabled complete logo suppresses all wordmark drawing. */
    if (GlobalConfig.ThemeLogoFileName) {
        path = themeImage(GlobalConfig.ThemeLogoFileName);
        if (!path || !SelfDir) return 0;
        letters = egLoadImage(SelfDir, path, TRUE);
        if (!letters) return 0;
        if (letters->Width < 2 || letters->Height < 2 ||
            letters->Width > 8192 || letters->Height > 8192) {
            egFreeImage(letters);
            return 0;
        }
        plateWidth = letters->Width;
        plateHeight = letters->Height;
        if (plateWidth > background->Width * 3 / 4) {
            plateHeight = plateHeight * (background->Width * 3 / 4) / plateWidth;
            plateWidth = background->Width * 3 / 4;
        }
        if (plateHeight > background->Height / 3) {
            plateWidth = plateWidth * (background->Height / 3) / plateHeight;
            plateHeight = background->Height / 3;
        }
        if (plateWidth < 2 || plateHeight < 2) {
            egFreeImage(letters);
            return 0;
        }
        if (letters->Width != plateWidth || letters->Height != plateHeight) {
            EG_IMAGE *resized = egScaleImage(letters, plateWidth, plateHeight);
            egFreeImage(letters);
            if (!resized) return 0;
            letters = resized;
        }
        left = (background->Width - plateWidth) / 2;
        top = background->Height / 5;
        region = egCropImage(background, left, top, plateWidth, plateHeight);
        if (!region) {
            egFreeImage(letters);
            return 0;
        }
        egComposeImage(region, letters, 0, 0);
        egDrawImage(region, left, top);
        egFreeImage(region);
        egFreeImage(letters);
        LOG(1, LOG_LINE_NORMAL, L"BOOT configured complete PNG logo drawn");
        return top + plateHeight;
    }

    size = background->Width / 16;
    if (size > 116) size = 116;
    if (size < 44) size = 44;
    wordWidth = egComputeTextWidthAtPixelHeight(L"BOOT", MB_FONT_TITLE, size);
    if (!wordWidth || wordWidth > background->Width / 2) return 0;

    slashHeight = (size * 75) / 100;
    slashWidth = (slashHeight * 4) / 3;
    waveHeight = size / 6;
    if (waveHeight < 10) waveHeight = 10;
    waveWidth = (wordWidth * 92) / 100;
    gap = size / 8;

    path = themeImage(GlobalConfig.ThemeMarkFileName);
    if (path) bars = loadWordmarkPng(path, slashWidth, slashHeight);
    if (!bars) {
        slashWidth = 0;
        gap = 0;
    }

    path = themeImage(GlobalConfig.ThemeUnderlineFileName);
    if (path) wave = loadWordmarkPng(path, waveWidth, waveHeight);
    if (!wave) waveHeight = 0;

    plateWidth = slashWidth + gap + wordWidth + 12;
    plateHeight = size + waveHeight + 22;
    if (plateWidth > background->Width || plateHeight > background->Height) {
        egFreeImage(bars);
        egFreeImage(wave);
        return 0;
    }
    letters = egCreateFilledImage(plateWidth, plateHeight, TRUE, &clear);
    if (!letters) {
        egFreeImage(bars);
        egFreeImage(wave);
        return 0;
    }
    if (bars)
        egComposeImage(letters, bars, 0, (size - slashHeight) / 2);
    egRenderTextAtPixelHeight(L"BOOT", letters, slashWidth + gap, 2, 0,
                              MB_FONT_TITLE, size);
    /* Apply the silver lettering finish only to rasterised TrueType glyphs.
     * The mark and underline retain the source pixels of their PNG assets. */
    for (y = 0; y < size + 2; ++y)
        for (x = slashWidth + gap; x < plateWidth; ++x) {
            EG_PIXEL *pixel = &letters->PixelData[y * letters->Width + x];
            UINTN shade;
            if (!pixel->a) continue;
            shade = y < plateHeight / 3 ? 245 :
                    (y < plateHeight * 2 / 3 ? 214 : 233);
            pixel->r = (UINT8)shade;
            pixel->g = (UINT8)(shade + (245 - shade) / 3);
            pixel->b = (UINT8)(shade + (255 - shade) / 2);
        }
    if (wave)
        egComposeImage(letters, wave,
                       slashWidth + gap + (wordWidth - waveWidth) / 2, size + 2);
    egFreeImage(bars);
    egFreeImage(wave);

    left = (background->Width - plateWidth) / 2;
    top = background->Height / 5;
    region = egCropImage(background, left, top, plateWidth, plateHeight);
    if (!region) {
        egFreeImage(letters);
        return 0;
    }
    egComposeImage(region, letters, 0, 0);
    egDrawImage(region, left, top);
    egFreeImage(region);
    egFreeImage(letters);
    LOG(1, LOG_LINE_NORMAL, L"BOOT configured wordmark rendered");
    return top + plateHeight;
}

/* Transparent, smoked-graphite selection plate with a fine cyan highlight,
 * matched to Common's Night surfaces and the website's #27DCE9 accent.
 * Draw the actual OS icon on top using the existing menu compositor. */
static EG_IMAGE *makeThemePlate(UINTN size, BOOLEAN selected) {
    UINT8 red=selected?39:174;
    UINT8 green=selected?220:182;
    UINT8 blue=selected?233:189;
    EG_IMAGE *image;
    EG_PIXEL blank={0,0,0,0};
    UINTN x,y;
    INTN radius;
    if(size<32 || size>1024)return NULL;
    image=egCreateFilledImage(size,size,TRUE,&blank);
    if(!image)return NULL;
    radius=(INTN)(size/9);
    if(radius<5)radius=5;
    for(y=0;y<size;++y)for(x=0;x<size;++x) {
        INTN ix=(INTN)x,iy=(INTN)y;
        INTN low=(INTN)(size/14),high=(INTN)size-low-1;
        INTN dx=0,dy=0;
        INTN dist,edge;
        EG_PIXEL *p=&image->PixelData[y*size+x];
        if(ix<low+radius)dx=low+radius-ix;
        else if(ix>high-radius)dx=ix-(high-radius);
        if(iy<low+radius)dy=low+radius-iy;
        else if(iy>high-radius)dy=iy-(high-radius);
        if(dx&&dy) {
            dist=dx*dx+dy*dy;
            if(dist>(radius+5)*(radius+5))continue;
            edge=(INTN)radius*radius-dist;
            if(edge<-(radius*8)) {
                p->r=red;p->g=green;p->b=blue;p->a=selected?18:7;
                continue;
            }
            if(edge<0) {p->r=red;p->g=green;p->b=blue;p->a=selected?145:60;continue;}
            if(edge<radius*3) {p->r=red;p->g=green;p->b=blue;p->a=selected?210:130;continue;}
        } else {
            if(ix<low-5 || ix>high+5 || iy<low-5 || iy>high+5)
                continue;
            if(ix<low || ix>high || iy<low || iy>high) {
                p->r=red;p->g=green;p->b=blue;p->a=selected?22:5;continue;
            }
            if(ix<=low+2 || ix>=high-2 || iy<=low+2 || iy>=high-2) {
                p->r=red;p->g=green;p->b=blue;p->a=selected?235:115;continue;
            }
        }
        p->r=9;p->g=16;p->b=21;p->a=selected?48:75;
    }
    return image;
}

/* Create a caller-owned selection plate; NULL denotes invalid size or OOM.
 */
EG_IMAGE *BootThemeSelection(UINTN size) {
    return makeThemePlate(size,TRUE);
}
/* Create a caller-owned unselected plate; NULL denotes invalid size or OOM.
 */
EG_IMAGE *BootThemeTile(UINTN size) {
    return makeThemePlate(size,FALSE);
}

/*
 * BOOT / Icon resolution
 *
 * OS icon lookup and graphical fallbacks. Selects external, embedded or
 * placeholder artwork for discovered entries. Icon lookup is independent of
 * executable discovery.
 */

#include "global.h"
#include "boot_services.h"
#include "boot_ui.h"
#include "boot_services.h"
#include "boot_loaders.h"
#include "boot_services.h"
#include "boot_ui.h"

typedef struct {
    EG_IMAGE    *Image;
    CHAR16      *FileName;
    UINTN       IconSize;
} BUILTIN_ICON;

BUILTIN_ICON BuiltinIconTable[BUILTIN_ICON_COUNT] = {
   { NULL, L"func_about", ICON_SIZE_SMALL },
   { NULL, L"func_reset", ICON_SIZE_SMALL },
   { NULL, L"func_shutdown", ICON_SIZE_SMALL },
   { NULL, L"func_exit", ICON_SIZE_SMALL },
   { NULL, L"func_firmware", ICON_SIZE_SMALL },
   { NULL, L"func_csr_rotate", ICON_SIZE_SMALL },
   { NULL, L"func_hidden", ICON_SIZE_SMALL },
   { NULL, L"func_install", ICON_SIZE_SMALL },
   { NULL, L"func_bootorder", ICON_SIZE_SMALL },
   { NULL, L"tool_shell", ICON_SIZE_SMALL },
   { NULL, L"tool_part", ICON_SIZE_SMALL },
   { NULL, L"tool_rescue", ICON_SIZE_SMALL },
   { NULL, L"tool_apple_rescue", ICON_SIZE_SMALL },
   { NULL, L"tool_windows_rescue", ICON_SIZE_SMALL },
   { NULL, L"tool_mok_tool", ICON_SIZE_SMALL },
   { NULL, L"tool_fwupdate", ICON_SIZE_SMALL },
   { NULL, L"tool_memtest", ICON_SIZE_SMALL },
   { NULL, L"tool_netboot", ICON_SIZE_SMALL },
   { NULL, L"vol_internal", ICON_SIZE_BADGE },
   { NULL, L"vol_external", ICON_SIZE_BADGE },
   { NULL, L"vol_optical", ICON_SIZE_BADGE },
   { NULL, L"vol_net", ICON_SIZE_BADGE },
   { NULL, L"vol_efi", ICON_SIZE_BADGE },
   { NULL, L"mouse", ICON_SIZE_MOUSE }
};

/**
 * The table caches one image per built-in ID, including the generated placeholder
 * when disk lookup fails. A returned pointer is shared by all menu entries using
 * that ID. Releasing or editing its pixel data affects subsequent draws.
 */
EG_IMAGE * BuiltinIcon(IN UINTN Id)
{
    if (Id >= BUILTIN_ICON_COUNT)
        return NULL;

    if (BuiltinIconTable[Id].Image == NULL) {
       BuiltinIconTable[Id].Image = egFindIcon(BuiltinIconTable[Id].FileName, GlobalConfig.IconSizes[BuiltinIconTable[Id].IconSize]);
       if (BuiltinIconTable[Id].Image == NULL)
          BuiltinIconTable[Id].Image = DummyImage(GlobalConfig.IconSizes[BuiltinIconTable[Id].IconSize]);
    }  

    return BuiltinIconTable[Id].Image;
}

/**
 * Try the comma-separated candidates in caller order using the boot_ or os_
 * prefix. For a missing boot logo the fallback name is tried under both prefixes
 * before generating a placeholder. Text-only mode skips lookup and allocation
 * entirely.
 */
EG_IMAGE * LoadOSIcon(IN CHAR16 *OSIconName OPTIONAL, IN CHAR16 *FallbackIconName, BOOLEAN BootLogo)
{
    EG_IMAGE        *Image = NULL;
    CHAR16          *CutoutName, *BaseName;
    UINTN           Index = 0;

    LOG(4, LOG_LINE_NORMAL, L"Entering LoadOSIcon()");
    if (GlobalConfig.TextOnly)       
        return NULL;

    LOG(4, LOG_LINE_NORMAL, L"Trying to find an icon from '%s'", OSIconName);

    while (((CutoutName = FindCommaDelimited(OSIconName, Index++)) != NULL) && (Image == NULL)) {
       BaseName = PoolPrint(L"%s_%s", BootLogo ? L"boot" : L"os", CutoutName);
       Image = egFindIcon(BaseName, GlobalConfig.IconSizes[ICON_SIZE_BIG]);
       MyFreePool(CutoutName);
       MyFreePool(BaseName);
    }

    if (Image == NULL) {
       BaseName = PoolPrint(L"%s_%s", BootLogo ? L"boot" : L"os", FallbackIconName);
       LOG(4, LOG_LINE_NORMAL, L"Trying to find an icon from '%s'", BaseName);
       Image = egFindIcon(BaseName, GlobalConfig.IconSizes[ICON_SIZE_BIG]);
       MyFreePool(BaseName);
    }

    if (BootLogo && (Image == NULL)) {
       BaseName = PoolPrint(L"os_%s", FallbackIconName);
       LOG(4, LOG_LINE_NORMAL, L"Trying to find an icon from '%s'", BaseName);
       Image = egFindIcon(BaseName, GlobalConfig.IconSizes[ICON_SIZE_BIG]);
       MyFreePool(BaseName);
    }

    if (Image == NULL) {
       LOG(4, LOG_LINE_NORMAL, L"Setting dummy image");
       Image = DummyImage(GlobalConfig.IconSizes[ICON_SIZE_BIG]);
    }

    return Image;
}  

static EG_PIXEL BlackPixel  = { 0x00, 0x00, 0x00, 0 };

/*
 * Constructs placeholder graphics when requested imagery is unavailable;
 * using this result must not change the selected loader path.
 */
EG_IMAGE * DummyImage(IN UINTN PixelSize)
{
    EG_IMAGE        *Image;
    UINTN           x, y, LineOffset;
    CHAR8           *Ptr, *YPtr;

    Image = egCreateFilledImage(PixelSize, PixelSize, TRUE, &BlackPixel);

    LineOffset = PixelSize * 4;

    YPtr = (CHAR8 *)Image->PixelData + ((PixelSize - 32) >> 1) * (LineOffset + 4);
    for (y = 0; y < 32; y++) {
        Ptr = YPtr;
        for (x = 0; x < 32; x++) {
            if (((x + y) % 12) < 6) {
                *Ptr++ = 0;
                *Ptr++ = 0;
                *Ptr++ = 0;
            } else {
                *Ptr++ = 0;
                *Ptr++ = 255;
                *Ptr++ = 255;
            }
            *Ptr++ = 144;
        }
        YPtr += LineOffset;
    }

    return Image;
}
