/* SPDX-License-Identifier: MIT */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <net/if.h>
#include <ctype.h>
#include <fcntl.h>
#include <readpassphrase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "Crypto.h"

enum { kNameBytes = 32, kKeyBytes = 32, kDriverSeconds = 60, kJoinSeconds = 20 };

static const char *sFirmware = "/usr/share/firmware/openfwwf";
static const char *sSettings = "/etc/wifi.conf";

static io_object_t findDriver(void)
{
   return IOServiceGetMatchingService(kIOMasterPortDefault, IOServiceMatching("OpenBCM43"));
}

static CFTypeRef copyProperty(CFStringRef key, CFTypeID type)
{
   io_object_t service = findDriver();
   CFTypeRef value = service ? IORegistryEntryCreateCFProperty(service, key, NULL, 0) : NULL;

   if (service)
      IOObjectRelease(service);
   if (value && CFGetTypeID(value) != type) {
      CFRelease(value);
      value = NULL;
   }
   return value;
}

static int isTrue(CFStringRef key)
{
   CFTypeRef value = copyProperty(key, CFBooleanGetTypeID());
   int result = value && CFBooleanGetValue(value);

   if (value)
      CFRelease(value);
   return result;
}

static void copyState(char *text, size_t bytes)
{
   CFTypeRef state = copyProperty(CFSTR("State"), CFStringGetTypeID());

   strlcpy(text, "idle", bytes);
   if (state) {
      CFStringGetCString(state, text, bytes, kCFStringEncodingASCII);
      CFRelease(state);
   }
}

static int sendCommand(CFDictionaryRef dictionary)
{
   io_object_t service = findDriver();
   kern_return_t status;

   if (!service) {
      fprintf(stderr, "wifi: no Wi-Fi interface\n");
      return 1;
   }
   status = IORegistryEntrySetCFProperties(service, dictionary);
   IOObjectRelease(service);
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

static CFMutableDictionaryRef createCommand(void)
{
   return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static int sendFlag(CFStringRef key)
{
   CFMutableDictionaryRef dictionary = createCommand();
   int status;

   CFDictionarySetValue(dictionary, key, kCFBooleanTrue);
   status = sendCommand(dictionary);
   CFRelease(dictionary);
   return status;
}

static CFDataRef readFirmware(const char *name)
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
   CFMutableDictionaryRef command = createCommand(), files = createCommand();
   int i, status = 1;

   for (i = 0; i < 3; i++) {
      CFDataRef data = readFirmware(names[i]);
      CFStringRef key = CFStringCreateWithCString(NULL, names[i], kCFStringEncodingASCII);
      if (data) {
         CFDictionarySetValue(files, key, data);
         CFRelease(data);
      }
      CFRelease(key);
   }
   if (CFDictionaryGetCount(files) == 3) {
      CFDictionarySetValue(command, CFSTR("Firmware"), files);
      status = sendCommand(command);
   }
   CFRelease(files);
   CFRelease(command);
   return status;
}

static int bringUp(void)
{
   io_object_t service = findDriver();
   CFTypeRef name = NULL;
   struct ifreq request;
   int i, descriptor, status;

   for (i = 0; service && !name && i < kDriverSeconds; i++) {
      name = IORegistryEntrySearchCFProperty(service, kIOServicePlane, CFSTR("BSD Name"), NULL, kIORegistryIterateRecursively);
      if (!name)
         sleep(1);
   }
   if (service)
      IOObjectRelease(service);
   memset(&request, 0, sizeof(request));
   if (!name || CFGetTypeID(name) != CFStringGetTypeID() ||
         !CFStringGetCString(name, request.ifr_name, sizeof(request.ifr_name), kCFStringEncodingASCII)) {
      fprintf(stderr, "wifi: the interface has no name\n");
      return 1;
   }
   CFRelease(name);
   descriptor = socket(AF_INET, SOCK_DGRAM, 0);
   status = descriptor < 0 || ioctl(descriptor, SIOCGIFFLAGS, &request);
   if (!status && (request.ifr_flags & (IFF_UP | IFF_RUNNING)) != (IFF_UP | IFF_RUNNING)) {
      request.ifr_flags |= IFF_UP;
      status = ioctl(descriptor, SIOCSIFFLAGS, &request);
   }
   if (status)
      perror("wifi: cannot bring the interface up");
   if (descriptor >= 0)
      close(descriptor);
   return status != 0;
}

static int prepare(void)
{
   io_object_t service = findDriver();

   if (!service) {
      fprintf(stderr, "wifi: no Wi-Fi interface\n");
      return 1;
   }
   IOObjectRelease(service);
   if (geteuid()) {
      fprintf(stderr, "wifi: this needs root\n");
      return 1;
   }
   if (!isTrue(CFSTR("Firmware Loaded")) && loadFirmware())
      return 1;
   return bringUp();
}

static int readKey(const char *name, CryptoByte *key)
{
   char passphrase[66];
   size_t length, i;
   int status = 0;

   if (!readpassphrase("Passphrase: ", passphrase, sizeof(passphrase), RPP_ECHO_OFF | RPP_REQUIRE_TTY)) {
      fprintf(stderr, "wifi: no passphrase read (it must be typed at a terminal)\n");
      return 1;
   }
   length = strlen(passphrase);
   for (i = 0; i < length && isxdigit((unsigned char)passphrase[i]); i++)
      ;
   if (length == 64 && i == 64) {
      for (i = 0; i < kKeyBytes; i++) {
         unsigned value;
         sscanf(passphrase + 2 * i, "%2x", &value);
         key[i] = value;
      }
   } else if (length < 8 || length > 63) {
      fprintf(stderr, "wifi: a passphrase has 8 to 63 characters\n");
      status = 1;
   } else
      cryptoPBKDF2((const CryptoByte *)passphrase, length, (const CryptoByte *)name, strlen(name), 4096, key, kKeyBytes);
   memset(passphrase, 0, sizeof(passphrase));
   return status;
}

static int checkName(const char *name)
{
   if (strlen(name) >= 1 && strlen(name) <= kNameBytes)
      return 0;
   fprintf(stderr, "wifi: a network name has 1 to %d bytes\n", kNameBytes);
   return 1;
}

static int sendJoin(const char *name, const CryptoByte *key, int keep)
{
   CFMutableDictionaryRef command = createCommand();
   CFDataRef nameData = CFDataCreate(NULL, (const UInt8 *)name, strlen(name)), keyData = CFDataCreate(NULL, key, kKeyBytes);
   int status;

   CFDictionarySetValue(command, CFSTR("Join"), nameData);
   CFDictionarySetValue(command, CFSTR("Key"), keyData);
   if (keep)
      CFDictionarySetValue(command, CFSTR("Keep"), kCFBooleanTrue);
   status = sendCommand(command);
   CFRelease(command);
   CFRelease(nameData);
   CFRelease(keyData);
   return status;
}

static int awaitJoin(const char *name)
{
   char state[64] = "";
   int i;

   for (i = 0; i < kJoinSeconds * 2; i++) {
      usleep(500000);
      copyState(state, sizeof(state));
      if (!strcmp(state, "joined")) {
         printf("joined %s\n", name);
         return 0;
      }
      if (!strcmp(state, "idle"))
         break;
   }
   fprintf(stderr, "wifi: %s %s (see the system log)\n", strcmp(state, "idle") ? "still trying to join" : "could not join", name);
   return 1;
}

static const char *askName(void)
{
   static char name[kNameBytes + 2];

   if (readpassphrase("Network: ", name, sizeof(name), RPP_ECHO_ON | RPP_REQUIRE_TTY))
      return name;
   fprintf(stderr, "wifi: no network name read (it must be typed at a terminal)\n");
   return NULL;
}

static int joinNetwork(const char *name)
{
   CryptoByte key[kKeyBytes];
   int status;

   if (prepare())
      return 1;
   if (!name)
      name = askName();
   if (!name || checkName(name) || readKey(name, key))
      return 1;
   status = sendJoin(name, key, 0);
   memset(key, 0, sizeof(key));
   return status ? status : awaitJoin(name);
}

static int saveNetwork(const char *name)
{
   CryptoByte key[kKeyBytes];
   char temporary[1024];
   int descriptor, i;
   FILE *file;

   if (geteuid()) {
      fprintf(stderr, "wifi: this needs root\n");
      return 1;
   }
   if (!name)
      name = askName();
   if (!name || checkName(name))
      return 1;
   if (strpbrk(name, "\r\n")) {
      fprintf(stderr, "wifi: this name does not fit on one line\n");
      return 1;
   }
   if (readKey(name, key))
      return 1;
   snprintf(temporary, sizeof(temporary), "%s.XXXXXX", sSettings);
   descriptor = mkstemp(temporary);
   file = descriptor < 0 ? NULL : fdopen(descriptor, "w");
   if (file) {
      fprintf(file, "network %s\nkey ", name);
      for (i = 0; i < kKeyBytes; i++)
         fprintf(file, "%02x", key[i]);
      fprintf(file, "\n");
   }
   memset(key, 0, sizeof(key));
   if (!file || fchmod(descriptor, 0600) || fflush(file) || fsync(descriptor) || fclose(file) || rename(temporary, sSettings)) {
      perror(sSettings);
      if (descriptor >= 0)
         unlink(temporary);
      return 1;
   }
   printf("saved in %s\n", sSettings);
   return 0;
}

static int readSettings(char *name, CryptoByte *key)
{
   char line[256];
   struct stat info;
   int descriptor = open(sSettings, O_RDONLY | O_NOFOLLOW), gotName = 0, gotKey = 0, i;
   FILE *file = descriptor < 0 ? NULL : fdopen(descriptor, "r");

   if (!file) {
      perror(sSettings);
      return 1;
   }
   if (fstat(descriptor, &info) || !S_ISREG(info.st_mode) || info.st_uid != 0 || (info.st_mode & 077)) {
      fprintf(stderr, "wifi: %s must be a file of root's that nobody else can read\n", sSettings);
      fclose(file);
      return 1;
   }
   while (fgets(line, sizeof(line), file)) {
      line[strcspn(line, "\r\n")] = 0;
      if (!strncmp(line, "network ", 8) && strlen(line + 8) >= 1 && strlen(line + 8) <= kNameBytes) {
         strcpy(name, line + 8);
         gotName = 1;
      } else if (!strncmp(line, "key ", 4) && strlen(line + 4) == 2 * kKeyBytes &&
            strspn(line + 4, "0123456789abcdefABCDEF") == 2 * kKeyBytes) {
         for (i = 0; i < kKeyBytes; i++) {
            unsigned value;
            sscanf(line + 4 + 2 * i, "%2x", &value);
            key[i] = value;
         }
         gotKey = 1;
      } else if (line[0] && line[0] != '#') {
         fprintf(stderr, "wifi: %s has a line that is neither a network nor a key\n", sSettings);
         gotName = gotKey = 0;
         break;
      }
   }
   memset(line, 0, sizeof(line));
   fclose(file);
   if (!gotName || !gotKey) {
      fprintf(stderr, "wifi: %s needs one network line and one key line\n", sSettings);
      memset(key, 0, kKeyBytes);
      return 1;
   }
   return 0;
}

static int startNetwork(void)
{
   CryptoByte key[kKeyBytes];
   char name[kNameBytes + 1], state[64];
   int status, i;

   if (access(sSettings, F_OK))
      return 0;
   if (readSettings(name, key))
      return 1;
   for (i = 0; i < kDriverSeconds; i++) {
      io_object_t service = findDriver();
      if (service) {
         IOObjectRelease(service);
         break;
      }
      sleep(1);
   }
   if (i == kDriverSeconds) {
      fprintf(stderr, "wifi: no Wi-Fi interface\n");
      memset(key, 0, sizeof(key));
      return 0;
   }
   status = prepare();
   copyState(state, sizeof(state));
   if (!status && strcmp(state, "idle")) {
      fprintf(stderr, "wifi: the interface is busy\n");
      status = 1;
   }
   if (!status)
      status = sendJoin(name, key, 1);
   memset(key, 0, sizeof(key));
   return status ? status : awaitJoin(name);
}

static int numberOf(CFDictionaryRef dictionary, const char *key, long *number)
{
   CFStringRef name = CFStringCreateWithCString(NULL, key, kCFStringEncodingASCII);
   CFTypeRef value = CFDictionaryGetValue(dictionary, name);
   SInt32 result = 0;
   int found = value && CFGetTypeID(value) == CFNumberGetTypeID();

   CFRelease(name);
   if (found)
      CFNumberGetValue(value, kCFNumberSInt32Type, &result);
   *number = result;
   return found;
}

static long number(CFDictionaryRef dictionary, const char *key)
{
   long result;

   numberOf(dictionary, key, &result);
   return result;
}

static int printStatus(int verbose)
{
   static const char *names[] = { "Joins", "Losses", "Transmit Stalls", "Slot Time", "Seconds", "Beacons", "Frames Queued", "Frames Reported", "Frames Acknowledged",
      "Frame Tries", "Frames Refused", "Transmit Errors", "Packets Dropped", "Data Sent", "Data Received", "Receive Errors",
      "Decryption Errors", "Replays", "Duplicates", "Duplicates With Retry", "Out Of Order", "Group Replays", "Missing",
      "Plaintext Dropped", "Fragments Dropped", "Group Rekeys", "Power Samples", "Power Estimate", "OFDM Frames", "OFDM Frames Sent", "OFDM Power Samples",
      "OFDM Power Estimate", "Power Limit", "Baseband Attenuation", "Radio Attenuation",
      "Highest Estimate", "Highest OFDM Estimate" };
   io_object_t service = findDriver();
   CFDictionaryRef statistics;
   char state[64];
   size_t i;
   long value;

   if (!service) {
      fprintf(stderr, "wifi: no Wi-Fi interface\n");
      return 1;
   }
   IOObjectRelease(service);
   copyState(state, sizeof(state));
   printf("%s\n", state);
   statistics = copyProperty(CFSTR("Statistics"), CFDictionaryGetTypeID());
   if (!statistics)
      return 0;
   if (!strcmp(state, "joined")) {
      printf("channel %ld, signal about %ld dBm, sending at %.1f Mbit/s and about %.1f dBm", number(statistics, "Channel"),
         number(statistics, "Signal"), number(statistics, "Rate") / 2.0, number(statistics, "Power Estimate") / 4.0);
      if (number(statistics, "OFDM Power Samples"))
         printf(", OFDM at about %.1f dBm", number(statistics, "OFDM Power Estimate") / 4.0);
      printf("\n");
   }
   for (i = 0; verbose && i < sizeof(names) / sizeof(names[0]); i++)
      if (numberOf(statistics, names[i], &value))
         printf("%-22s %ld\n", names[i], value);
   CFRelease(statistics);
   return 0;
}

static void printName(CFDictionaryRef network)
{
   CFDataRef data = CFDictionaryGetValue(network, CFSTR("Name"));
   CFIndex i, bytes = data && CFGetTypeID(data) == CFDataGetTypeID() ? CFDataGetLength(data) : 0;
   int hidden = 1;

   for (i = 0; i < bytes; i++)
      hidden &= CFDataGetBytePtr(data)[i] == 0;
   if (hidden) {
      printf("(hidden)\n");
      return;
   }
   for (i = 0; i < bytes; i++) {
      UInt8 byte = CFDataGetBytePtr(data)[i];
      if (byte < 0x20 || byte >= 0x7F || byte == '\\')
         printf("\\x%02x", byte);
      else
         putchar(byte);
   }
   putchar('\n');
}

static CFComparisonResult compareSignal(const void *a, const void *b, void *context)
{
   long left = number(a, "Signal"), right = number(b, "Signal");

   return left > right ? kCFCompareLessThan : left < right ? kCFCompareGreaterThan : kCFCompareEqualTo;
}

static int scanNetworks(void)
{
   CFMutableArrayRef sorted;
   CFArrayRef networks;
   CFIndex i;

   if (prepare() || sendFlag(CFSTR("Scan")))
      return 1;
   for (i = 0; i < 40 && (i < 1 || isTrue(CFSTR("Scanning"))); i++)
      usleep(100000);
   networks = copyProperty(CFSTR("Networks"), CFArrayGetTypeID());
   if (!networks) {
      fprintf(stderr, "wifi: the scan did not finish\n");
      return 1;
   }
   sorted = CFArrayCreateMutableCopy(NULL, 0, networks);
   CFArraySortValues(sorted, CFRangeMake(0, CFArrayGetCount(sorted)), compareSignal, NULL);
   printf("Channel  Signal  Security  Name\n");
   for (i = 0; i < CFArrayGetCount(sorted); i++) {
      CFDictionaryRef network = CFArrayGetValueAtIndex(sorted, i);
      printf("%7ld  %3ld dBm  %-8s  ", number(network, "Channel"), number(network, "Signal"),
         number(network, "CCMP") ? "WPA2" : number(network, "Privacy") ? "other" : "open");
      printName(network);
   }
   CFRelease(sorted);
   CFRelease(networks);
   return 0;
}

static int usage(void)
{
   fprintf(stderr, "usage: wifi [-f firmware folder] [-c settings file] command\n"
      "  scan             list the networks heard\n"
      "  join [network]   ask for the passphrase and join\n"
      "  status [-v]      print the state, with -v the counters\n"
      "  leave            leave the network\n"
      "  save [network]   ask for the passphrase and write the settings file\n"
      "  start            join the settings file's network, and keep trying\n"
      "  firmware         load the firmware\n");
   return 1;
}

int main(int argc, char **argv)
{
   int option;

   while ((option = getopt(argc, argv, "+f:c:")) != -1) {
      if (option == 'f')
         sFirmware = optarg;
      else if (option == 'c')
         sSettings = optarg;
      else
         return usage();
   }
   argc -= optind;
   argv += optind;
   if (argc == 1 && !strcmp(argv[0], "firmware"))
      return loadFirmware();
   if (argc == 1 && !strcmp(argv[0], "scan"))
      return scanNetworks();
   if (argc == 1 && !strcmp(argv[0], "status"))
      return printStatus(0);
   if (argc == 2 && !strcmp(argv[0], "status") && !strcmp(argv[1], "-v"))
      return printStatus(1);
   if (argc == 1 && !strcmp(argv[0], "leave"))
      return sendFlag(CFSTR("Leave"));
   if (argc == 1 && !strcmp(argv[0], "start"))
      return startNetwork();
   if ((argc == 1 || argc == 2) && !strcmp(argv[0], "join"))
      return joinNetwork(argv[1]);
   if ((argc == 1 || argc == 2) && !strcmp(argv[0], "save"))
      return saveNetwork(argv[1]);
   return usage();
}
