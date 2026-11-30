/* SPDX-License-Identifier: MIT */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <readpassphrase.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "Crypto.h"

static const char *sFirmware = "/usr/share/firmware/openfwwf";

static io_object_t findDriver(void)
{
   return IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("OpenBCM43"));
}

static int setValue(CFStringRef key, CFTypeRef value, CFStringRef key2, CFTypeRef value2)
{
   io_object_t service = findDriver();
   const void *keys[2] = { key, key2 }, *values[2] = { value, value2 };
   CFDictionaryRef dictionary = CFDictionaryCreate(NULL, keys, values, key2 ? 2 : 1,
      &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
   kern_return_t status;

   if (!service) {
      fprintf(stderr, "wifi: no Wi-Fi interface\n");
      return 1;
   }
   status = IORegistryEntrySetCFProperties(service, dictionary);
   CFRelease(dictionary);
   if (status == kIOReturnNotPrivileged)
      fprintf(stderr, "wifi: this needs root\n");
   else if (status == kIOReturnBusy)
      fprintf(stderr, "wifi: the interface is busy\n");
   else if (status == kIOReturnNotReady)
      fprintf(stderr, "wifi: the interface is down or has no firmware\n");
   else if (status)
      fprintf(stderr, "wifi: 0x%08x\n", status);
   return status != 0;
}

static CFDataRef readFile(const char *name)
{
   char path[1024];
   unsigned char buffer[65536];
   FILE *file;
   size_t bytes;

   snprintf(path, sizeof(path), "%s/%s.fw", sFirmware, name);
   file = fopen(path, "rb");
   if (!file) {
      perror(path);
      return NULL;
   }
   bytes = fread(buffer, 1, sizeof(buffer), file);
   fclose(file);
   return CFDataCreate(NULL, buffer, bytes);
}

static int loadFirmware(void)
{
   static const char *names[3] = { "ucode5", "b0g0initvals5", "b0g0bsinitvals5" };
   CFMutableDictionaryRef dictionary = CFDictionaryCreateMutable(NULL, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
   int i, status;

   for (i = 0; i < 3; i++) {
      CFDataRef data = readFile(names[i]);
      CFStringRef key = CFStringCreateWithCString(NULL, names[i], kCFStringEncodingASCII);
      if (!data)
         return 1;
      CFDictionarySetValue(dictionary, key, data);
      CFRelease(data);
      CFRelease(key);
   }
   status = setValue(CFSTR("Firmware"), dictionary, NULL, NULL);
   CFRelease(dictionary);
   return status;
}

static int readKey(const char *name, CFDataRef *data)
{
   char passphrase[65];
   CryptoByte key[32];
   size_t length, i;

   if (!readpassphrase("Passphrase: ", passphrase, sizeof(passphrase), RPP_ECHO_OFF | RPP_REQUIRE_TTY)) {
      fprintf(stderr, "wifi: no passphrase read (it must be typed at a terminal)\n");
      return 1;
   }
   length = strlen(passphrase);
   for (i = 0; i < length && isxdigit((unsigned char)passphrase[i]); i++)
      ;
   if (length == 64 && i == 64) {
      for (i = 0; i < 32; i++) {
         unsigned value;
         sscanf(passphrase + 2 * i, "%2x", &value);
         key[i] = value;
      }
   } else if (length < 8 || length > 63) {
      memset(passphrase, 0, sizeof(passphrase));
      fprintf(stderr, "wifi: a passphrase has 8 to 63 characters\n");
      return 1;
   } else
      cryptoPBKDF2((const CryptoByte *)passphrase, length, (const CryptoByte *)name, strlen(name), 4096, key, sizeof(key));
   memset(passphrase, 0, sizeof(passphrase));
   *data = CFDataCreate(NULL, key, sizeof(key));
   memset(key, 0, sizeof(key));
   return 0;
}

static int printState(void)
{
   io_object_t service = findDriver();
   CFStringRef state;
   char text[64] = "idle";

   if (!service) {
      fprintf(stderr, "wifi: no Wi-Fi interface\n");
      return 1;
   }
   state = IORegistryEntryCreateCFProperty(service, CFSTR("State"), NULL, 0);
   if (state && CFGetTypeID(state) == CFStringGetTypeID())
      CFStringGetCString(state, text, sizeof(text), kCFStringEncodingASCII);
   printf("%s\n", text);
   return 0;
}

static int joinNetwork(const char *name, int wantsKey)
{
   CFDataRef nameData = CFDataCreate(NULL, (const UInt8 *)name, strlen(name)), keyData = NULL;
   int status, i;

   if (strlen(name) < 1 || strlen(name) > 32) {
      fprintf(stderr, "wifi: a network name has 1 to 32 bytes\n");
      return 1;
   }
   if (wantsKey && readKey(name, &keyData))
      return 1;
   status = setValue(CFSTR("Join"), nameData, keyData ? CFSTR("Key") : NULL, keyData);
   if (keyData)
      CFRelease(keyData);
   if (status)
      return status;
   for (i = 0; i < 40; i++) {
      io_object_t service = findDriver();
      CFStringRef state = service ? IORegistryEntryCreateCFProperty(service, CFSTR("State"), NULL, 0) : NULL;
      char text[64] = "";
      if (state && CFGetTypeID(state) == CFStringGetTypeID())
         CFStringGetCString(state, text, sizeof(text), kCFStringEncodingASCII);
      if (i > 2 && !strcmp(text, "joined")) {
         printf("joined %s\n", name);
         return 0;
      }
      if (i > 2 && !strcmp(text, "idle")) {
         fprintf(stderr, "wifi: could not join %s (see the system log)\n", name);
         return 1;
      }
      usleep(500000);
   }
   fprintf(stderr, "wifi: still trying\n");
   return 1;
}

int main(int argc, char **argv)
{
   int status = 1;

   if (argc > 2 && !strcmp(argv[1], "-f")) {
      sFirmware = argv[2];
      argv += 2;
      argc -= 2;
   }
   if (argc == 2 && !strcmp(argv[1], "firmware"))
      status = loadFirmware();
   else if (argc == 2 && !strcmp(argv[1], "status"))
      status = printState();
   else if (argc == 2 && !strcmp(argv[1], "scan"))
      status = setValue(CFSTR("Scan"), kCFBooleanTrue, NULL, NULL);
   else if (argc == 2 && !strcmp(argv[1], "leave"))
      status = setValue(CFSTR("Leave"), kCFBooleanTrue, NULL, NULL);
   else if (argc == 3 && !strcmp(argv[1], "join"))
      status = joinNetwork(argv[2], 1);
   else {
      fprintf(stderr, "usage: wifi [-f firmware folder] firmware | scan | status | leave | join <network>\n");
      return 1;
   }
   return status;
}
