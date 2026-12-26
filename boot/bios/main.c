// SPDX-License-Identifier: GPL-3.0-only

#include <stdint.h>

#include "video/video.h"
#include <bits.h>
#include <colors.h>
#include <logging.h>
#include <paths.h>
#include <status.h>

#define DL_RESOLVE
#include <dl/binding_gen.h>
#include <dl/callback.h>
#include <dl/loader.h>
#undef DL_RESOLVE

typedef struct CoreFsOperations CoreFsOperations;
typedef struct MbiTagFramebuffer MbiTagFramebuffer;
typedef struct BootParams BootParams;

static int init_framebuffer_info(void);
static void print_bios_drive_list(void);
static void print_stage3_fs_location(void);

/* Multiboot2 tag types */
#define MBI_TAG_END 0
#define MBI_TAG_MMAP 6
#define MBI_TAG_FRAMEBUFFER 8

#define STAGE3_ALIGN 0x1000u
#define STAGE3_MIN_ADDR 0x200000u

struct CoreFsOperations
{
   int (*Initialize)(const uint8_t *, uint32_t, const uint8_t *,
                     const uint8_t *);
   int (*Open)(const char *);
   int (*Read)(int, void *, int);
   int (*Close)(int);
   int (*GetSize)(int);
   int (*Seek)(int, uint32_t);
   int (*DISK_Read)(uint8_t drive, uint16_t cylinder, uint8_t sector,
                    uint8_t head, uint8_t count, void *buffer);
   int (*DISK_ReadLBA)(uint8_t drive, uint64_t lba, uint16_t count,
                       void *buffer);
};

struct MbiTagFramebuffer
{
   uint32_t type;
   uint32_t size;
   uint64_t framebuffer_addr;
   uint32_t framebuffer_pitch;
   uint32_t framebuffer_width;
   uint32_t framebuffer_height;
   uint8_t framebuffer_bpp;
   uint8_t framebuffer_type;
   uint16_t reserved;
   uint8_t red_field_position;
   uint8_t red_mask_size;
   uint8_t green_field_position;
   uint8_t green_mask_size;
   uint8_t blue_field_position;
   uint8_t blue_mask_size;
   uint8_t rgb_reserved[2];
};

struct __attribute__((packed)) BootParams
{
   MbiTagFramebuffer *mbi_tags;
   CoreFsOperations *corefs_ops;
   uint8_t available_outputs;
   uint8_t boot_drive;
   uint8_t *bios_drive_list;
   uint8_t bios_drive_count;
   uint8_t *corefs_partition_uuid;
   uint8_t *corefs_partition_label;
};

int g_PreferredOutput = OUTPUT_VGATEXT;

static BootParams s_BootParams = {0};
static DL_CallbackOperations s_DlCallbackOps = {0};
static uint8_t s_Stage3Shdrs[4096];

static int corefs_read_exact(int fd, void *buffer, uint32_t count)
{
   uint8_t *dst = (uint8_t *)buffer;
   uint32_t done = 0;

   while (done < count)
   {
      int rc = s_BootParams.corefs_ops->Read(fd, dst + done,
                                             (int)(count - done));
      if (rc <= 0) return rc < 0 ? rc : -EIO;
      done += (uint32_t)rc;
   }

   return SUCCESS;
}

static bool find_stage3_window(size_t size, uint8_t **out)
{
   if (!out || size == 0) return false;

   uint8_t *base = (uint8_t *)s_BootParams.mbi_tags;
   if (!base) return false;

   uint32_t total_size = *(uint32_t *)(base - 8);
   if (total_size < 16 || total_size > 0x1000) return false;

   uint8_t *end = base + total_size - 8;
   uint8_t *ptr = base;
   uint64_t best = 0;

   while (ptr + 8 <= end)
   {
      uint32_t type = *(uint32_t *)ptr;
      uint32_t tag_size = *(uint32_t *)(ptr + 4);
      if (tag_size < 8 || tag_size > (size_t)(end - ptr)) return false;
      if (type == MBI_TAG_END) break;

      if (type == MBI_TAG_MMAP && tag_size >= 16)
      {
         uint32_t entry_size = *(uint32_t *)(ptr + 8);
         if (entry_size < 20 || (tag_size - 16) % entry_size != 0)
            return false;
         uint32_t count = (tag_size - 16) / entry_size;
         uint8_t *entry = ptr + 16;

         for (uint32_t i = 0; i < count; i++, entry += entry_size)
         {
            uint64_t region_base = *(uint64_t *)entry;
            uint64_t region_len = *(uint64_t *)(entry + 8);
            uint32_t region_type = *(uint32_t *)(entry + 16);
            if (region_type != 1 || region_len == 0) continue;
            if (region_base >= 0xFFFFFFFFULL) continue;

            uint64_t region_end = region_base + region_len;
            if (region_end < region_base || region_end > 0xFFFFFFFFULL)
               region_end = 0xFFFFFFFFULL;
            if (region_end <= region_base) continue;
            if (region_end - region_base < size) continue;

            uint64_t candidate =
                (region_end - size) & ~(uint64_t)(STAGE3_ALIGN - 1);
            if (candidate < region_base || candidate < STAGE3_MIN_ADDR)
               continue;
            if (candidate > best) best = candidate;
         }
      }

      ptr += tag_size;
      ptr = (uint8_t *)(((uintptr_t)ptr + 7) & ~(uintptr_t)7);
   }

   if (best == 0 || best > UINTPTR_MAX) return false;
   *out = (uint8_t *)(uintptr_t)best;
   return true;
}

static int init_framebuffer_info(void)
{
   uint8_t *base = (uint8_t *)s_BootParams.mbi_tags;
   uint32_t total_size = *(uint32_t *)(base - 8);
   MbiTagFramebuffer *tag = s_BootParams.mbi_tags;

   if (total_size < 16 || total_size > 0x1000)
      return -EINVAL;
   uint8_t *end = base + total_size - 8;

   while ((uint8_t *)tag + 8 <= end)
   {
      if (tag->size < 8 || tag->size > (size_t)(end - (uint8_t *)tag))
         return -EINVAL;
      if (tag->type == MBI_TAG_END)
         return tag->size == 8 ? SUCCESS : -EINVAL;

      if (tag->type == MBI_TAG_FRAMEBUFFER &&
          tag->size >= sizeof(MbiTagFramebuffer))
      {
         if (tag->framebuffer_type == 1)
         {
            VBE_Info info;
            info.framebuffer_addr = tag->framebuffer_addr;
            info.pitch = tag->framebuffer_pitch;
            info.width = tag->framebuffer_width;
            info.height = tag->framebuffer_height;
            info.bpp = tag->framebuffer_bpp;
            info.red_field_position = tag->red_field_position;
            info.red_mask_size = tag->red_mask_size;
            info.green_field_position = tag->green_field_position;
            info.green_mask_size = tag->green_mask_size;
            info.blue_field_position = tag->blue_field_position;
            info.blue_mask_size = tag->blue_mask_size;
            VBE_SetInfo(&info);
         }
      }

      /* Advance to next tag (8-byte aligned); size is in bytes. */
      tag = (MbiTagFramebuffer *)((uint8_t *)tag + tag->size);
      tag = (MbiTagFramebuffer *)(((uintptr_t)tag + 7) & ~(uintptr_t)7);
   }

   return -EINVAL;
}

static void print_bios_drive_list(void)
{
   uint32_t i;

   printf("Detected BIOS drives:\n");

   if (!s_BootParams.bios_drive_list || s_BootParams.bios_drive_count == 0)
   {
      printf("  (none)\n");
      return;
   }

   for (i = 0; i < s_BootParams.bios_drive_count; i++)
   {
      printf("  0x%x\n", s_BootParams.bios_drive_list[i]);
   }
}

static void print_stage3_fs_location(void)
{
   printf("Partition label: \"");
   for (int i = 0; i < 32; i++)
   {
      printf("%c", s_BootParams.corefs_partition_label[i]);
   }
   printf("\".\n");

   printf("Partition UUID: ");
   for (int i = 0; i < 16; i++)
   {
      printf("%02x", s_BootParams.corefs_partition_uuid[i]);
   }
   printf(".\n");
}

static void print_memory_map(void)
{
   uint8_t *ptr = (uint8_t *)s_BootParams.mbi_tags;
   printf("Memory Map:\n");
   for (;;)
   {
      uint32_t type = *(uint32_t *)ptr;
      uint32_t size = *(uint32_t *)(ptr + 4);

      if (type == MBI_TAG_END) break;

      if (type == MBI_TAG_MMAP)
      {
         if (size < 16)
            break;
         uint32_t entry_size = *(uint32_t *)(ptr + 8);
         if (entry_size < 20 || (size - 16) % entry_size != 0)
            break;
         /* uint32_t entry_version = *(uint32_t *)(ptr + 12); */
         uint8_t *entry = ptr + 16;
         uint32_t total_size = size - 16;
         uint32_t count = total_size / entry_size;
         uint32_t i;

         for (i = 0; i < count; i++)
         {
            uint64_t base = *(uint64_t *)entry;
            uint64_t len = *(uint64_t *)(entry + 8);
            uint32_t type2 = *(uint32_t *)(entry + 16);

            printf("  base=%llx\n", (unsigned long long)base);
            printf("  len =%llx\n", (unsigned long long)len);
            printf("  type=%d\n", (int)type2);
            printf("  --\n");

            entry += entry_size;
         }
      }

      /* Advance to next tag (8-byte aligned) */
      ptr += size;
      ptr = (uint8_t *)(((uintptr_t)ptr + 7) & ~(uintptr_t)7);
   }
}

/* Print which output systems are reported as available. */
static void print_available_outputs(void)
{
   printf("Available outputs:\n");

   if (s_BootParams.available_outputs & (1 << OUTPUT_VBE)) printf("  VBE\n");
   if (s_BootParams.available_outputs & (1 << OUTPUT_VGA))
      printf("  VGA graphics\n");
   if (s_BootParams.available_outputs & (1 << OUTPUT_VGATEXT))
      printf("  VGA text\n");
   if (s_BootParams.available_outputs & (1 << OUTPUT_UART))
      printf("  UART (COM1)\n");
}

static void print_boot_drive_number(void)
{
   char *driveType;
   if (s_BootParams.boot_drive == 0xe0)
      driveType = "CD/DVD";
   else if (s_BootParams.boot_drive < 0x80)
      driveType = "Floppy Disk";
   else
      driveType = "Hard Disk";

   printf("Boot drive information:\n");

   printf("  Boot Drive Number: 0x%x.\n", s_BootParams.boot_drive);

   printf("  Booted from a %s.\n", driveType);
}

static void print_corefs_memory_address(void)
{
   printf("Corefs Module location: %p.\n",
          (const void *)s_BootParams.corefs_ops);
}

static int init_fs(void)
{
   logfmt(LOG_INFO, "Entering filesystem setup.\n");

   int rc = s_BootParams.corefs_ops->Initialize(
       s_BootParams.bios_drive_list, s_BootParams.bios_drive_count,
       s_BootParams.corefs_partition_uuid, s_BootParams.corefs_partition_label);
   if (rc != SUCCESS)
   {
      logfmt(LOG_ERROR, "  FS_Initialize failed: %d.\n", rc);
   }
   else
   {
      logfmt(LOG_INFO, "  FS initialized successful.\n");
   }
   return rc;
}

static int init_main_boot(void)
{
   int rc;

   logfmt(LOG_INFO, "Loading libTheBootloader.\n");

   int fd = s_BootParams.corefs_ops->Open(THEBOOTLOADER_SO_PATH);
   if (fd < 0)
   {
      logfmt(LOG_ERROR, "  Failed to open %s: %d\n", THEBOOTLOADER_SO_PATH, fd);
      return fd;
   }

   int file_size = s_BootParams.corefs_ops->GetSize(fd);
   if (file_size <= 0)
   {
      s_BootParams.corefs_ops->Close(fd);
      logfmt(LOG_ERROR, "  Failed to get size of %s\n", THEBOOTLOADER_SO_PATH);
      return file_size < 0 ? file_size : -EIO;
   }

   uint8_t header[64];
   uint32_t header_len = (uint32_t)file_size < sizeof(header)
                             ? (uint32_t)file_size
                             : (uint32_t)sizeof(header);
   if (header_len < 16)
   {
      s_BootParams.corefs_ops->Close(fd);
      return -EINVAL;
   }

   rc = corefs_read_exact(fd, header, header_len);
   if (rc != SUCCESS)
   {
      s_BootParams.corefs_ops->Close(fd);
      return rc;
   }

   if (header[0] != 0x7F || header[1] != 'E' || header[2] != 'L' ||
       header[3] != 'F' || header[5] != 1)
   {
      s_BootParams.corefs_ops->Close(fd);
      return -EINVAL;
   }

   uint32_t shoff = 0;
   uint16_t shentsize = 0;
   uint16_t shnum = 0;

   if (header[4] == 1)
   {
      if (header_len < 52) goto bad_elf;
      shoff = *(uint32_t *)(header + 32);
      shentsize = *(uint16_t *)(header + 46);
      shnum = *(uint16_t *)(header + 48);
   }
   else if (header[4] == 2)
   {
      if (header_len < 64) goto bad_elf;
      uint64_t shoff64 = *(uint64_t *)(header + 40);
      if (shoff64 > 0xFFFFFFFFULL) goto bad_elf;
      shoff = (uint32_t)shoff64;
      shentsize = *(uint16_t *)(header + 58);
      shnum = *(uint16_t *)(header + 60);
   }
   else
   {
      goto bad_elf;
   }

   if (shnum == 0 || shentsize == 0 || shoff > (uint32_t)file_size)
      goto bad_elf;

   uint32_t shdr_bytes = (uint32_t)shentsize * shnum;
   if (shdr_bytes > sizeof(s_Stage3Shdrs) ||
       shdr_bytes > (uint32_t)file_size - shoff)
      goto bad_elf;

   if (s_BootParams.corefs_ops->Seek(fd, shoff) != SUCCESS ||
       corefs_read_exact(fd, s_Stage3Shdrs, shdr_bytes) != SUCCESS ||
       s_BootParams.corefs_ops->Seek(fd, 0) != SUCCESS)
   {
      s_BootParams.corefs_ops->Close(fd);
      return -EIO;
   }

   size_t required = 0;
   rc = DL_ComputeLoadedSize(header, (size_t)file_size, s_Stage3Shdrs, shnum,
                            &required);
   if (rc != SUCCESS)
   {
      s_BootParams.corefs_ops->Close(fd);
      logfmt(LOG_ERROR, "  Invalid stage3 ELF header\n");
      return rc;
   }

   if (required > (size_t)-1 - (STAGE3_ALIGN - 1))
   {
      s_BootParams.corefs_ops->Close(fd);
      return -ENOMEM;
   }
   size_t capacity =
       (required + (STAGE3_ALIGN - 1)) & ~(size_t)(STAGE3_ALIGN - 1);

   uint8_t *stage3_buf = NULL;
   if (!find_stage3_window(capacity, &stage3_buf))
   {
      s_BootParams.corefs_ops->Close(fd);
      logfmt(LOG_ERROR, "  No memory for stage3 (%u KiB)\n",
             (unsigned)(capacity / 1024));
      return -ENOMEM;
   }

   logfmt(LOG_INFO, "  Stage3 window: 0x%x (%u KiB)\n",
          (unsigned)(uintptr_t)stage3_buf, (unsigned)(capacity / 1024));

   rc = corefs_read_exact(fd, stage3_buf, (uint32_t)file_size);
   s_BootParams.corefs_ops->Close(fd);
   if (rc != SUCCESS)
   {
      logfmt(LOG_ERROR, "  Failed to read %s\n", THEBOOTLOADER_SO_PATH);
      return rc;
   }

   int total = file_size;
   logfmt(LOG_INFO, "  Read %d bytes from %s\n", total, THEBOOTLOADER_SO_PATH);

   // Populate s_DlCallbackOps
   s_DlCallbackOps.DISK_Read = s_BootParams.corefs_ops->DISK_Read;
   s_DlCallbackOps.DISK_ReadLBA = s_BootParams.corefs_ops->DISK_ReadLBA;
   s_DlCallbackOps.IO_InB = inb;
   s_DlCallbackOps.IO_OutB = outb;
   s_DlCallbackOps.IO_InW = inw;
   s_DlCallbackOps.IO_OutW = outw;
   s_DlCallbackOps.IO_InL = inl;
   s_DlCallbackOps.IO_OutL = outl;
   s_DlCallbackOps.Wait = wait;
   s_DlCallbackOps.Open = s_BootParams.corefs_ops->Open;
   s_DlCallbackOps.Read = s_BootParams.corefs_ops->Read;
   s_DlCallbackOps.Close = s_BootParams.corefs_ops->Close;
   s_DlCallbackOps.GetSize = s_BootParams.corefs_ops->GetSize;
   s_DlCallbackOps.Seek = s_BootParams.corefs_ops->Seek;
   s_DlCallbackOps.Video_ClearScreen = Video_ClearScreen;
   s_DlCallbackOps.Video_SetLogLevel = Video_SetLogLevel;
   s_DlCallbackOps.Video_GetHeight = Video_GetHeight;
   s_DlCallbackOps.Video_IsText = Video_IsText;
   s_DlCallbackOps.Video_GetWidth = Video_GetWidth;
   s_DlCallbackOps.Video_PutChar = Video_PutChar;
   s_DlCallbackOps.Video_PutPixel = Video_PutPixel;
   s_DlCallbackOps.logfmt = logfmt;

   int callback_found = 0;
   for (int i = 0; i + 4 <= total; i++)
   {
      size_t patch_size = sizeof(uintptr_t);
      if (stage3_buf[i] != 'V' || stage3_buf[i + 1] != 'L' ||
          stage3_buf[i + 2] != 'S' || stage3_buf[i + 3] != 'O' ||
          i + 4 + patch_size > (size_t)total)
         continue;

      *(uintptr_t *)(stage3_buf + i + 4) =
          (uintptr_t)&s_DlCallbackOps;
      callback_found = 1;
      break;
   }

   if (!callback_found)
   {
      logfmt(LOG_ERROR, "  Stage3 callback signature not found\n");
      return -EINVAL;
   }

   void *handle = DL_LoadLibrary(stage3_buf, (size_t)total, capacity);
   if (!handle)
   {
      logfmt(LOG_ERROR, "  DL_LoadLibrary failed\n");
      return -EINVAL;
   }

   if (dl_resolve_all(handle) != 0)
   {
      logfmt(LOG_ERROR, "  dl_resolve_all failed\n");
      return -EINVAL;
   }

   logfmt(LOG_INFO, "  Stage3 loaded and resolved successfully.\n");
   return SUCCESS;

bad_elf:
   s_BootParams.corefs_ops->Close(fd);
   logfmt(LOG_ERROR, "  Invalid stage3 ELF header\n");
   return -EINVAL;
}

static int init_conf(void)
{
   CONF_GlobalBoot *conf = NULL;
   int rc;

   logfmt(LOG_INFO, "Parsing config file: %s.\n", THEBOOTLOADER_CONF_PATH);

   rc = g_MainBootOperations.CONF_ParseConf(THEBOOTLOADER_CONF_PATH);
   if (rc != SUCCESS)
   {
      logfmt(LOG_ERROR, "Config parse failed (%d).\n", rc);
      return rc;
   }

   g_MainBootOperations.CONF_GetGlobal(&conf);
   if (conf)
   {
      logfmt(LOG_INFO, "Loaded %d boot profile(s), default is '%s'.\n",
             conf->profile_count, conf->profiles[conf->default_profile].name);
   }

   return SUCCESS;
}

static int init_kb(void)
{
   int rc;

   logfmt(LOG_INFO, "Initializing keyboard driver(s).\n");

   rc = g_MainBootOperations.KB_Initialize();
   if (rc != SUCCESS)
   {
      logfmt(LOG_ERROR,
             "Failed to initialize keyboard driver(s) with error code %d, you "
             "will not be able to use your keyboard.\n",
             rc);
      return rc;
   }

   const char *default_keyboard = g_MainBootOperations.KB_GetDefaultKB();
   if (default_keyboard != NULL)
   {
      logfmt(LOG_INFO, "Using %s as primary keyboard device.\n",
             default_keyboard);
   }
   else
   {
      logfmt(LOG_WARNING, "No keyboards detected.\n");
   }

   return SUCCESS;
}

static int greet(void)
{
   CONF_GlobalBoot *conf = NULL;
   int selected = -1;

   g_MainBootOperations.CONF_GetGlobal(&conf);
   if (!conf || conf->profile_count <= 0)
      return selected;

   selected = g_MainBootOperations.Greet_Show(conf);
   if (selected < 0)
      logfmt(LOG_ERROR, "Greeter failed (%d).\n", selected);
   else
      logfmt(LOG_INFO, "Selected boot profile %d: '%s'.\n", selected,
             conf->profiles[selected].title);

   return selected;
}

static int load(int profile_id)
{
   CONF_BootProfile *profile = NULL;

   if (profile_id < 0) return profile_id;

   g_MainBootOperations.CONF_GetProfile(&profile, profile_id);
   if (!profile) return -EINVAL;

   return g_MainBootOperations.Load_Main(profile);
}

int main(const BootParams *boot_params)
{
   int rc;

   if (!boot_params || !boot_params->mbi_tags || !boot_params->corefs_ops ||
       !boot_params->corefs_ops->Initialize || !boot_params->corefs_ops->Open ||
       !boot_params->corefs_ops->Read || !boot_params->corefs_ops->Close ||
       !boot_params->corefs_ops->GetSize || !boot_params->corefs_ops->Seek)
      return -EINVAL;

   s_BootParams = *boot_params;

   rc = init_framebuffer_info();
   if (rc != SUCCESS)
      return rc;

   g_PreferredOutput = OUTPUT_UART; /* fallback  */
   if (s_BootParams.available_outputs & (1 << OUTPUT_VGATEXT))
      g_PreferredOutput = OUTPUT_VGATEXT;
   if (s_BootParams.available_outputs & (1 << OUTPUT_VGA))
      g_PreferredOutput = OUTPUT_VGA;
   if ((s_BootParams.available_outputs & (1 << OUTPUT_VBE)) && VBE_HasInfo())
      g_PreferredOutput = OUTPUT_VBE;

   rc = Video_Initialize();
   if (rc != SUCCESS)
      return rc;

#ifdef DEBUG
   Video_SetLogLevel(LOG_INFO);
   print_available_outputs();
   print_memory_map();
   print_boot_drive_number();
   print_bios_drive_list();
   print_corefs_memory_address();
   print_stage3_fs_location();
#else
   Video_SetLogLevel(LOG_WARNING);
#endif

   rc = init_fs();
   if (rc != SUCCESS)
      return rc;

   rc = init_main_boot();
   if (rc != SUCCESS)
      return rc;

   rc = init_conf();
   if (rc != SUCCESS)
      return rc;

   rc = init_kb();
   if (rc != SUCCESS)
      return rc;

   int profile_id = greet();
   if (profile_id >= 0)
   {
      int load_rc = load(profile_id);
      if (load_rc != SUCCESS)
         logfmt(LOG_ERROR, "Loader failed (%d).\n", load_rc);
   }

   for (;;)
      ;
}
