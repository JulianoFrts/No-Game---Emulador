/* Attachments of the mail lists: the client previews the item with `+16 << 27` (0x140619AE8 received, 0x140619BE0 sent), so +16 is the 5 bit duration type.
 * Official capture 20261031-130638: 0 for normal items and 0x1F (not 0xF8000000) for a permanent one. */
#include "OnMail.c"
#include <assert.h>
static UInt32 read32(const UInt8 *p) { UInt32 v; memcpy(&v, p, 4); return v; }
static Void hexItem(char *out, UInt64 serial, UInt64 options, UInt32 duration) {
 UInt8 raw[30] = {0};
 memcpy(raw, &serial, 8); memcpy(raw + 16, &options, 8); memcpy(raw + 26, &duration, 4);
 for (Int32 i = 0; i < 30; i++) sprintf(out + i * 2, "%02x", raw[i]);
}
static UInt32 slotType(Bool sent, UInt32 duration) {
 static UInt8 record[MAIL_RECEIVED_RECORD]; char hex[61]; memset(record, 0, sizeof(record));
 hexItem(hex, 0x13d, 7, duration);
 MailAppendAttachments(record, sent, "0", hex);
 UInt8 *target = record + (sent ? 78 : 90);
 UInt64 serial, options; memcpy(&serial, target, 8); memcpy(&options, target + 8, 8); assert(serial == 0x13d && options == 7);
 return read32(target + 16);
}
int main(void) {
 for (Int32 sent = 0; sent < 2; sent++) {
  assert(slotType(sent, 0) == 0);
  assert(slotType(sent, 0xF8000000u) == 31);
  /* type 17 with a date: the preview only has the type */
  assert(slotType(sent, (17u << 27) | 0x1234u) == 17);
 }
 return 0;
}
