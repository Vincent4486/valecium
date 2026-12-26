// SPDX-License-Identifier: GPL-3.0-only

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <status.h>

#include "backend.h"

#if defined(BOOTLOADER_BIOS) && (defined(I686) || defined(x86_64))

#include <dl/callback.h>

#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

#define PCI_CLASS_USB 0x0C
#define PCI_SUBCLASS_UHCI 0x03

#define UHCI_REG_CMD 0x00
#define UHCI_REG_INTR 0x04
#define UHCI_REG_FLBASE 0x08
#define UHCI_REG_SOFMOD 0x0C
#define UHCI_REG_PORT1 0x10

#define UHCI_CMD_RUN 0x0001
#define UHCI_CMD_RESET 0x0002
#define UHCI_CMD_MAXP 0x0080

#define UHCI_PORT_CCS 0x0001
#define UHCI_PORT_CSC 0x0002
#define UHCI_PORT_PED 0x0004
#define UHCI_PORT_PEC 0x0008
#define UHCI_PORT_RSVD 0x0080
#define UHCI_PORT_LS 0x0100
#define UHCI_PORT_RESET 0x0200
#define UHCI_PORT_REMOTE 0xE000
#define UHCI_PORT_RWC (UHCI_PORT_CSC | UHCI_PORT_PEC)

#define UHCI_PTR_TERMINATE 0x0001
#define UHCI_PTR_QH 0x0002
#define UHCI_PTR_DEPTH 0x0004

#define TD_CTRL_ERROR_MASK 0x007E0000u
#define TD_CTRL_LOW_SPEED (1u << 26)
#define TD_CTRL_ACTIVE (1u << 23)

#define TD_PID_OUT 0xE1
#define TD_PID_IN 0x69
#define TD_PID_SETUP 0x2D

#define USB_MAX_PACKET 8

typedef struct
{
   volatile uint32_t link;
   volatile uint32_t status;
   volatile uint32_t token;
   volatile uint32_t buffer;
} UsbTd;

typedef struct
{
   volatile uint32_t link;
   volatile uint32_t element;
   volatile uint32_t reserved[2];
} UsbQh;

#define USB_TD_COUNT 40
#define USB_FRAME_COUNT 1024
#define USB_DESC_SIZE 256
#define USB_PENDING_COUNT 8

static UsbTd s_Tds[USB_TD_COUNT] __attribute__((aligned(16)));
static UsbQh s_Qh __attribute__((aligned(16)));
static volatile uint32_t s_FrameList[USB_FRAME_COUNT]
    __attribute__((aligned(4096)));
static uint8_t s_SetupPacket[8] __attribute__((aligned(16)));
static uint8_t s_Descriptor[USB_DESC_SIZE] __attribute__((aligned(16)));
static uint8_t s_Report[8] __attribute__((aligned(16)));
static uint8_t s_LastReport[8];
static KB_Key s_PendingKeys[USB_PENDING_COUNT];
static uint32_t s_PendingIndex;
static uint32_t s_PendingCount;

static uint16_t s_IoBase;
static uint8_t s_UsbAddress;
static uint8_t s_UsbMaxPacket;
static uint8_t s_IntEndpoint;
static uint8_t s_IntMaxPacket;
static uint8_t s_IntToggle;
static bool s_LowSpeed;
static bool s_Connected;

static inline uint32_t td_phys(const UsbTd *td)
{
   return (uint32_t)(uintptr_t)td;
}

static inline uint32_t qh_phys(const UsbQh *qh)
{
   return (uint32_t)(uintptr_t)qh;
}

static uint16_t uhci_read16(uint16_t reg)
{
   return g_DlCallbackOps->IO_InW((uint16_t)(s_IoBase + reg));
}

static void uhci_write16(uint16_t reg, uint16_t value)
{
   g_DlCallbackOps->IO_OutW((uint16_t)(s_IoBase + reg), value);
}

static void uhci_write32(uint16_t reg, uint32_t value)
{
   g_DlCallbackOps->IO_OutL((uint16_t)(s_IoBase + reg), value);
}

static uint32_t pci_read32(uint8_t dev, uint8_t func, uint8_t offset)
{
   uint32_t addr = 0x80000000u | ((uint32_t)dev << 11) |
                   ((uint32_t)func << 8) | (offset & 0xFC);

   g_DlCallbackOps->IO_OutL(PCI_CONFIG_ADDR, addr);
   return g_DlCallbackOps->IO_InL(PCI_CONFIG_DATA);
}

static void pci_write32(uint8_t dev, uint8_t func, uint8_t offset,
                        uint32_t value)
{
   uint32_t addr = 0x80000000u | ((uint32_t)dev << 11) |
                   ((uint32_t)func << 8) | (offset & 0xFC);

   g_DlCallbackOps->IO_OutL(PCI_CONFIG_ADDR, addr);
   g_DlCallbackOps->IO_OutL(PCI_CONFIG_DATA, value);
}

static bool uhci_find_controller(void)
{
   for (uint8_t dev = 0; dev < 32; dev++)
   {
      for (uint8_t func = 0; func < 8; func++)
      {
         uint32_t id = pci_read32(dev, func, 0x00);
         if ((id & 0xFFFF) == 0xFFFF) continue;

         uint32_t class_reg = pci_read32(dev, func, 0x08);
         uint8_t base_class = (uint8_t)(class_reg >> 24);
         uint8_t subclass = (uint8_t)(class_reg >> 16);
         uint8_t interface = (uint8_t)(class_reg >> 8);

         if (base_class != PCI_CLASS_USB ||
             subclass != PCI_SUBCLASS_UHCI || interface != 0)
            continue;

         uint32_t bar = pci_read32(dev, func, 0x20);
         if (!(bar & 1)) continue;

         pci_write32(dev, func, 0x04,
                     pci_read32(dev, func, 0x04) | 0x00000005u);
         s_IoBase = (uint16_t)(bar & ~0x1Fu);
         return true;
      }
   }

   return false;
}

static void td_prepare(UsbTd *td, uint32_t next, uint8_t pid,
                       uint8_t addr, uint8_t endpoint, uint8_t toggle,
                       const void *buffer, uint16_t length)
{
   uint32_t max_len = length ? (uint32_t)(length - 1) : 0x7FFu;
   uint32_t status = TD_CTRL_ACTIVE | (3u << 27);

   if (s_LowSpeed) status |= TD_CTRL_LOW_SPEED;

   td->link = next;
   td->status = status;
   td->token = (max_len << 21) | ((uint32_t)toggle << 19) |
               ((uint32_t)endpoint << 15) | ((uint32_t)addr << 8) | pid;
   td->buffer = (uint32_t)(uintptr_t)buffer;
}

static bool uhci_control(uint8_t bm_request, uint8_t request,
                         uint16_t value, uint16_t index, uint16_t length,
                         void *data)
{
   uint32_t max_packet = s_UsbMaxPacket ? s_UsbMaxPacket : USB_MAX_PACKET;
   uint32_t data_tds = 0;
   uint32_t td_count = 2;

   if (length)
      data_tds = (length + max_packet - 1) / max_packet;

   td_count += data_tds;
   if (td_count > USB_TD_COUNT) return false;

   s_SetupPacket[0] = bm_request;
   s_SetupPacket[1] = request;
   s_SetupPacket[2] = (uint8_t)(value & 0xFF);
   s_SetupPacket[3] = (uint8_t)(value >> 8);
   s_SetupPacket[4] = (uint8_t)(index & 0xFF);
   s_SetupPacket[5] = (uint8_t)(index >> 8);
   s_SetupPacket[6] = (uint8_t)(length & 0xFF);
   s_SetupPacket[7] = (uint8_t)(length >> 8);

   uint32_t idx = 0;
   td_prepare(&s_Tds[idx], 0, TD_PID_SETUP, s_UsbAddress, 0, 0,
              s_SetupPacket, 8);
   idx++;

   bool dir_in = (bm_request & 0x80) != 0;
   uint8_t toggle = 1;
   uint32_t remaining = length;
   uint8_t *ptr = (uint8_t *)data;

   while (remaining)
   {
      uint16_t chunk = (uint16_t)(remaining > max_packet ? max_packet
                                                         : remaining);
      td_prepare(&s_Tds[idx], 0, dir_in ? TD_PID_IN : TD_PID_OUT,
                 s_UsbAddress, 0, toggle, ptr, chunk);
      toggle ^= 1;
      ptr += chunk;
      remaining -= chunk;
      idx++;
   }

   uint8_t status_pid = dir_in ? TD_PID_OUT : TD_PID_IN;
   td_prepare(&s_Tds[idx], 0, status_pid, s_UsbAddress, 0, 1,
              s_SetupPacket, 0);
   idx++;

   for (uint32_t i = 0; i + 1 < idx; i++)
      s_Tds[i].link = td_phys(&s_Tds[i + 1]) | UHCI_PTR_DEPTH;
   s_Tds[idx - 1].link = UHCI_PTR_TERMINATE;

   s_Qh.element = td_phys(&s_Tds[0]);

   bool complete = false;
   for (uint32_t timeout = 0; timeout < 500; timeout++)
   {
      if (s_Qh.element & UHCI_PTR_TERMINATE)
      {
         complete = true;
         break;
      }

      bool error = false;
      for (uint32_t i = 0; i < idx; i++)
      {
         uint32_t status = s_Tds[i].status;
         if (!(status & TD_CTRL_ACTIVE) && (status & TD_CTRL_ERROR_MASK))
            error = true;
      }
      if (error) return false;

      g_DlCallbackOps->Wait(1);
   }

   if (!complete) return false;

   for (uint32_t i = 0; i < idx; i++)
   {
      uint32_t status = s_Tds[i].status;
      if ((status & TD_CTRL_ACTIVE) || (status & TD_CTRL_ERROR_MASK))
         return false;
   }

   return true;
}

static KB_Key hid_usage_to_key(uint8_t usage)
{
   if (usage >= 0x04 && usage <= 0x1D)
      return (KB_Key)(KB_KEY_A + (usage - 0x04));
   if (usage >= 0x1E && usage <= 0x26)
      return (KB_Key)(KB_KEY_1 + (usage - 0x1E));
   if (usage == 0x27) return KB_KEY_0;
   if (usage >= 0x3A && usage <= 0x45)
      return (KB_Key)(KB_KEY_F1 + (usage - 0x3A));
   if (usage >= 0x59 && usage <= 0x61)
      return (KB_Key)(KB_KEY_KP_1 + (usage - 0x59));

   switch (usage)
   {
   case 0x28:
      return KB_KEY_ENTER;
   case 0x29:
      return KB_KEY_ESCAPE;
   case 0x2A:
      return KB_KEY_BACKSPACE;
   case 0x2B:
      return KB_KEY_TAB;
   case 0x2C:
      return KB_KEY_SPACE;
   case 0x2D:
      return KB_KEY_MINUS;
   case 0x2E:
      return KB_KEY_EQUAL;
   case 0x2F:
      return KB_KEY_LBRACKET;
   case 0x30:
      return KB_KEY_RBRACKET;
   case 0x31:
      return KB_KEY_BACKSLASH;
   case 0x33:
      return KB_KEY_SEMICOLON;
   case 0x34:
      return KB_KEY_APOSTROPHE;
   case 0x35:
      return KB_KEY_GRAVE;
   case 0x36:
      return KB_KEY_COMMA;
   case 0x37:
      return KB_KEY_PERIOD;
   case 0x38:
      return KB_KEY_SLASH;
   case 0x39:
      return KB_KEY_CAPSLOCK;
   case 0x46:
      return KB_KEY_PRINTSCREEN;
   case 0x47:
      return KB_KEY_SCROLLLOCK;
   case 0x48:
      return KB_KEY_PAUSE;
   case 0x49:
      return KB_KEY_INSERT;
   case 0x4A:
      return KB_KEY_HOME;
   case 0x4B:
      return KB_KEY_PAGEUP;
   case 0x4C:
      return KB_KEY_DELETE;
   case 0x4D:
      return KB_KEY_END;
   case 0x4E:
      return KB_KEY_PAGEDOWN;
   case 0x4F:
      return KB_KEY_RIGHT;
   case 0x50:
      return KB_KEY_LEFT;
   case 0x51:
      return KB_KEY_DOWN;
   case 0x52:
      return KB_KEY_UP;
   case 0x53:
      return KB_KEY_NUMLOCK;
   case 0x54:
      return KB_KEY_KP_DIVIDE;
   case 0x55:
      return KB_KEY_KP_MULTIPLY;
   case 0x56:
      return KB_KEY_KP_MINUS;
   case 0x57:
      return KB_KEY_KP_PLUS;
   case 0x58:
      return KB_KEY_KP_ENTER;
   case 0x62:
      return KB_KEY_KP_0;
   case 0x63:
      return KB_KEY_KP_PERIOD;
   default:
      return KB_KEY_NONE;
   }
}

static bool usb_enumerate(uint8_t *interface_out)
{
   bool found_interface = false;
   bool found_endpoint = false;
   uint8_t config_value = 0;
   uint8_t interface_number = 0;

   s_UsbAddress = 0;
   s_UsbMaxPacket = USB_MAX_PACKET;

   if (!uhci_control(0x80, 0x06, 0x0100, 0, 8, s_Descriptor))
      return false;
   if (s_Descriptor[0] < 8 || s_Descriptor[1] != 1) return false;

   uint8_t packet = s_Descriptor[7];
   if (packet < 8 || packet > 64) return false;
   s_UsbMaxPacket = packet;

   uint16_t device_len = s_Descriptor[0];
   if (device_len < 8 || device_len > 64) return false;
   if (!uhci_control(0x80, 0x06, 0x0100, 0, device_len, s_Descriptor))
      return false;
   if (s_Descriptor[1] != 1) return false;

   if (!uhci_control(0x00, 0x05, 1, 0, 0, NULL)) return false;
   s_UsbAddress = 1;

   if (!uhci_control(0x80, 0x06, 0x0200, 0, 9, s_Descriptor))
      return false;
   if (s_Descriptor[1] != 2) return false;

   uint16_t total = (uint16_t)s_Descriptor[2] |
                    ((uint16_t)s_Descriptor[3] << 8);
   if (total < 9 || total > USB_DESC_SIZE) return false;
   config_value = s_Descriptor[5];

   if (!uhci_control(0x80, 0x06, 0x0200, 0, total, s_Descriptor))
      return false;

   uint32_t pos = 0;
   while (pos + 2 <= total)
   {
      uint8_t len = s_Descriptor[pos];
      uint8_t type = s_Descriptor[pos + 1];
      if (len < 2 || pos + len > total) return false;

      if (type == 4 && len >= 9)
      {
         found_interface =
             s_Descriptor[pos + 5] == 3 && s_Descriptor[pos + 6] == 1 &&
             s_Descriptor[pos + 7] == 1;
         if (found_interface)
         {
            interface_number = s_Descriptor[pos + 2];
            found_endpoint = false;
         }
      }
      else if (type == 5 && len >= 7 && found_interface)
      {
         uint8_t endpoint = s_Descriptor[pos + 2];
         uint8_t attributes = s_Descriptor[pos + 3];
         uint16_t mps = (uint16_t)s_Descriptor[pos + 4] |
                        ((uint16_t)s_Descriptor[pos + 5] << 8);

         if ((endpoint & 0x80) && (attributes & 0x03) == 3)
         {
            s_IntEndpoint = (uint8_t)(endpoint & 0x0F);
            s_IntMaxPacket = (uint8_t)(mps > 8 ? 8 : mps);
            if (s_IntMaxPacket == 0) s_IntMaxPacket = 8;
            found_endpoint = true;
            break;
         }
      }

      pos += len;
   }

   if (!found_interface || !found_endpoint) return false;

   if (!uhci_control(0x00, 0x09, config_value, 0, 0, NULL)) return false;
   if (!uhci_control(0x21, 0x0B, 0, interface_number, 0, NULL)) return false;
   if (!uhci_control(0x21, 0x0A, 0, interface_number, 0, NULL)) return false;

   *interface_out = interface_number;
   return true;
}

static bool uhci_enable_port(uint16_t reg)
{
   uint16_t status = uhci_read16(reg);
   if (!(status & UHCI_PORT_CCS)) return false;

   s_LowSpeed = (status & UHCI_PORT_LS) != 0;

   uhci_write16(reg, (uint16_t)((status & ~UHCI_PORT_RWC) |
                                UHCI_PORT_CSC | UHCI_PORT_PEC));
   g_DlCallbackOps->Wait(1);

   status = uhci_read16(reg);
   uhci_write16(reg, (uint16_t)((status & ~UHCI_PORT_RWC) |
                                UHCI_PORT_RESET));
   g_DlCallbackOps->Wait(50);

   status = uhci_read16(reg);
   uhci_write16(reg, (uint16_t)((status & ~UHCI_PORT_RWC) &
                                ~UHCI_PORT_RESET));
   g_DlCallbackOps->Wait(10);

   status = uhci_read16(reg);
   uhci_write16(reg, (uint16_t)((status & ~UHCI_PORT_RWC) |
                                UHCI_PORT_CSC | UHCI_PORT_PEC));
   g_DlCallbackOps->Wait(1);

   status = uhci_read16(reg);
   uhci_write16(reg, (uint16_t)((status & ~UHCI_PORT_RWC) | UHCI_PORT_PED));

   for (uint32_t i = 0; i < 50; i++)
   {
      status = uhci_read16(reg);
      if (status & UHCI_PORT_PED) return true;
      g_DlCallbackOps->Wait(1);
   }

   return false;
}

static void usb_arm_interrupt(void)
{
   td_prepare(&s_Tds[0], UHCI_PTR_TERMINATE, TD_PID_IN, s_UsbAddress,
              s_IntEndpoint, s_IntToggle, s_Report, s_IntMaxPacket);
   s_Qh.element = td_phys(&s_Tds[0]);
}

#endif

int usb_initialize(void)
{
#if !defined(BOOTLOADER_BIOS) || (!defined(I686) && !defined(x86_64))
   return -ENODEV;
#else
   if (!g_DlCallbackOps || !g_DlCallbackOps->IO_InB ||
       !g_DlCallbackOps->IO_OutB || !g_DlCallbackOps->IO_InW ||
       !g_DlCallbackOps->IO_OutW || !g_DlCallbackOps->IO_InL ||
       !g_DlCallbackOps->IO_OutL || !g_DlCallbackOps->Wait)
      return -ENODEV;

   s_Connected = false;
   s_PendingIndex = 0;
   s_PendingCount = 0;

   for (uint32_t i = 0; i < 8; i++)
      s_LastReport[i] = 0;

   if (!uhci_find_controller()) return -ENODEV;

   uhci_write16(UHCI_REG_CMD, UHCI_CMD_RESET);
   for (uint32_t i = 0; i < 100; i++)
   {
      if (!(uhci_read16(UHCI_REG_CMD) & UHCI_CMD_RESET)) break;
      g_DlCallbackOps->Wait(1);
   }

   uhci_write16(UHCI_REG_INTR, 0);
   s_Qh.link = UHCI_PTR_TERMINATE;
   s_Qh.element = UHCI_PTR_TERMINATE;
   for (uint32_t i = 0; i < USB_FRAME_COUNT; i++)
      s_FrameList[i] = qh_phys(&s_Qh) | UHCI_PTR_QH;

   uhci_write32(UHCI_REG_FLBASE, (uint32_t)(uintptr_t)s_FrameList);
   g_DlCallbackOps->IO_OutB((uint16_t)(s_IoBase + UHCI_REG_SOFMOD), 0x40);
   uhci_write16(UHCI_REG_CMD, UHCI_CMD_RUN | UHCI_CMD_MAXP);

   for (uint32_t port = 0; port < 8; port++)
   {
      uint16_t reg = (uint16_t)(UHCI_REG_PORT1 + port * 2);
      uint16_t status = uhci_read16(reg);

      if (!(status & UHCI_PORT_RSVD) || status == 0xFFFF ||
          (status & UHCI_PORT_REMOTE))
         break;
      if (!(status & UHCI_PORT_CCS)) continue;

      if (!uhci_enable_port(reg)) continue;

      uint8_t interface_number = 0;
      if (usb_enumerate(&interface_number))
      {
         s_IntToggle = 0;
         usb_arm_interrupt();
         s_Connected = true;
         return SUCCESS;
      }

      status = uhci_read16(reg);
      uhci_write16(reg, (uint16_t)(status & ~UHCI_PORT_PED));
   }

   return -ENODEV;

#endif
}

bool usb_poll(KB_Key *key)
{
#if !defined(BOOTLOADER_BIOS) || (!defined(I686) && !defined(x86_64))
   (void)key;
   return false;
#else
   if (!key || !s_Connected) return false;

   if (s_PendingIndex < s_PendingCount)
   {
      *key = s_PendingKeys[s_PendingIndex++];
      return true;
   }

   UsbTd *td = &s_Tds[0];
   uint32_t status = td->status;
   if (status & TD_CTRL_ACTIVE) return false;

   if (status & TD_CTRL_ERROR_MASK)
   {
      usb_arm_interrupt();
      return false;
   }

   uint32_t actual = (status + 1) & 0x7FF;

   if (actual >= 3 && actual <= sizeof(s_Report))
   {
      s_PendingIndex = 0;
      s_PendingCount = 0;

      for (uint32_t i = 2; i < actual && i < 8; i++)
      {
         uint8_t usage = s_Report[i];
         if (usage == 0) continue;

         bool already_down = false;
         for (uint32_t j = 2; j < 8; j++)
         {
            if (s_LastReport[j] == usage)
            {
               already_down = true;
               break;
            }
         }
         if (already_down) continue;

         KB_Key mapped = hid_usage_to_key(usage);
         if (mapped != KB_KEY_NONE && s_PendingCount < USB_PENDING_COUNT)
            s_PendingKeys[s_PendingCount++] = mapped;
      }

      for (uint32_t i = 0; i < 8; i++)
         s_LastReport[i] = i < actual ? s_Report[i] : 0;
   }

   s_IntToggle ^= 1;
   usb_arm_interrupt();

   if (s_PendingIndex < s_PendingCount)
   {
      *key = s_PendingKeys[s_PendingIndex++];
      return true;
   }

   return false;

#endif
}
