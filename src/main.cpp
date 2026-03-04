#include <Arduino.h>
#include "BluetoothSerial.h"
#include "FS.h"
#include <LittleFS.h>git pull origin main --allow-unrelated-histories

#define FORMAT_LITTLEFS_IF_FAILED true
#define MAX_FILES 32
#define MAX_PATH_LEN 64

// Transfer Commands
#define REQUEST_COMMAND "REQ\n"

String device_name = "sring";

// Check if Bluetooth is available
#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth is not enabled! Please run `make menuconfig` to and enable it
#endif

// Check Serial Port Profile
#if !defined(CONFIG_BT_SPP_ENABLED)
#error Serial Port Profile for Bluetooth is not available or not enabled. It is only available for the ESP32 chip.
#endif


struct FileQueue {
    char paths[MAX_FILES][MAX_PATH_LEN];

    size_t head = 0;   // index of oldest element
    size_t tail = 0;   // index of next insertion
    size_t count = 0;  // number of stored elements
};


BluetoothSerial SerialBT;
FileQueue recordingsQueue;
XModem xmodem;


bool enqueue(FileQueue& q, const char* path)
{
    if (q.count == MAX_FILES)
        return false;  // queue full

    strncpy(q.paths[q.tail], path, MAX_PATH_LEN - 1);
    q.paths[q.tail][MAX_PATH_LEN - 1] = '\0';

    q.tail = (q.tail + 1) % MAX_FILES;
    q.count++;

    return true;
}


bool dequeue(FileQueue& q, char* outPath)
{
    if (q.count == 0)
        return false;  // queue empty

    strncpy(outPath, q.paths[q.head], MAX_PATH_LEN);

    q.head = (q.head + 1) % MAX_FILES;
    q.count--;

    return true;
}


// Lists Files in the LittleFs directory
void readAvailableRecordings(fs::FS &fs, const char *dirname) {
  Serial.printf("Listing directory: %s\r\n", dirname);

  File root = fs.open(dirname);
  if (!root) {
    Serial.println("- failed to open directory");
    return;
  }
  if (!root.isDirectory()) {
    Serial.println(" - not a directory");
    return;
  }

  File file = root.openNextFile();
  while (file) {
    if (file.isDirectory()) {
      Serial.print("  DIR : ");
      Serial.println(file.name());
    } else {
      Serial.print("  FILE: ");
      Serial.print(file.path());
      Serial.print("\tSIZE: ");
      Serial.println(file.size());

      // Add to recordings list
      enqueue(recordingsQueue, file.path());
    }
    file = root.openNextFile();
  }
}


void deleteFile(fs::FS &fs, const char *path) {
  Serial.printf("Deleting file: %s\r\n", path);
  if (fs.remove(path)) {
    Serial.println("- file deleted");
  } else {
    Serial.println("- delete failed");
  }
}


// transmits file via SerialBT
void transmitFile(fs::FS &fs, const char *path) {
  Serial.printf("Reading file: %s\r\n", path);

  File file = fs.open(path);
  if (!file || file.isDirectory()) {
    Serial.println("- failed to open file for reading");
    return;
  }

  Serial.printf("Sending file: %s (%u bytes)\n", path, file.size());

  const size_t bufferSize = 128; // bytes per chunk
  uint8_t buffer[bufferSize];

  while (file.available()) {
        size_t bytesRead = file.read(buffer, bufferSize);
        SerialBT.write(buffer, bytesRead);
    }

    file.close();
    Serial.println("\nFile transmission completed!");
    SerialBT.printf("------------");
}


void setup() {
  Serial.begin(115200);
  SerialBT.begin(device_name);
  //SerialBT.deleteAllBondedDevices(); // Uncomment this to delete paired devices; Must be called after begin

  // Setup LittleFs
  if (!LittleFS.begin(FORMAT_LITTLEFS_IF_FAILED)) {
    Serial.println("LittleFS Mount Failed");
    return;
  }

  readAvailableRecordings(LittleFS, "/"); //List files currently on the LittleFs Partition

  Serial.printf("The device with name \"%s\" is started.\nNow you can pair it with Bluetooth!\n", device_name.c_str());
}


void loop() {
  if (SerialBT.connected() && recordingsQueue.count > 0) {
    char path[MAX_PATH_LEN];

    while (dequeue(recordingsQueue, path)) {
      transmitFile(LittleFS, path);
      //deleteFile(LittleFS, path); TODO: removed for testing
    }
  }
  delay(500);
}

