#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>
#include <vector>

const char* ssid = "BayLayn_CheckIn"; 
const char* password = "password123"; 

ESP8266WebServer server(80);

struct Attendee {
  String id;
  String name;
  String school; 
  bool checkedIn;
  String timeIn; 
};
std::vector<Attendee> attendeeList;

String clean(String str) {
  String out = "";
  for (unsigned int i = 0; i < str.length(); i++) {
    if (str[i] >= 32 && str[i] <= 126) out += str[i];
  }
  out.trim();
  return out;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n\n--- SYSTEM STARTING ---");

  if (!LittleFS.begin()) {
    Serial.println("LittleFS Mount Failed");
    return;
  }

  // ✨ MEMORY FIX 1: Pre-allocate space for up to 550 attendees 
  // This prevents the ESP8266 from crashing when resizing the vector
  attendeeList.reserve(550);

  // 1. LOAD DATABASE (Now grabbing the School too!)
  File file = LittleFS.open("/attendees.csv", "r");
  if (file) {
    while (file.available()) {
      String line = file.readStringUntil('\n');
      int comma1 = line.indexOf(',');
      int comma2 = line.indexOf(',', comma1 + 1);
      int comma3 = line.indexOf(',', comma2 + 1);
      
      if (comma1 > 0 && comma2 > comma1) { 
        Attendee a;
        a.id = clean(line.substring(0, comma1));
        a.name = line.substring(comma1 + 1, comma2);
        
        // Grab school from between the 2nd and 3rd comma
        if (comma3 > comma2) {
          a.school = line.substring(comma2 + 1, comma3);
        } else {
          a.school = line.substring(comma2 + 1);
        }
        a.school.replace("\r", ""); 
        
        a.checkedIn = false;
        a.timeIn = "Pending"; 
        if (a.id.length() > 0) attendeeList.push_back(a);
      }
    }
    file.close();
    Serial.printf("Loaded %d attendees.\n", attendeeList.size());
  }

  // 2. RESTORE BACKUP (If power is lost during the event)
  File backup = LittleFS.open("/backup_log.txt", "r");
  if (backup) {
    Serial.println("Restoring previous check-ins from backup...");
    while (backup.available()) {
      String line = backup.readStringUntil('\n');
      int comma = line.indexOf(',');
      if (comma != -1) {
        String b_id = clean(line.substring(0, comma));
        String b_time = line.substring(comma + 1);
        b_time.replace("\r", "");
        
        for (size_t i = 0; i < attendeeList.size(); i++) {
          if (attendeeList[i].id == b_id) {
            attendeeList[i].checkedIn = true;
            attendeeList[i].timeIn = b_time;
            break;
          }
        }
      }
    }
    backup.close();
  }

  WiFi.softAP(ssid, password);

  // 3. ROUTE: Check-In Logic
  server.on("/checkin", HTTP_GET, []() {
    String inputId = clean(server.arg("id"));
    String time = server.arg("time");
    
    for (size_t i = 0; i < attendeeList.size(); i++) {
      if (attendeeList[i].id == inputId) {
        if (attendeeList[i].checkedIn) {
          server.send(200, "text/plain", "ALREADY");
          return;
        }
        
        // Update RAM
        attendeeList[i].checkedIn = true;
        attendeeList[i].timeIn = time; 
        
        // ✨ SAVE TO PERMANENT BACKUP IMMEDIATELY
        File logFile = LittleFS.open("/backup_log.txt", "a");
        logFile.println(inputId + "," + time);
        logFile.close();

        server.send(200, "text/plain", "✅ WELCOME: " + attendeeList[i].name);
        return;
      }
    }
    server.send(200, "text/plain", "ID Not Found");
  });

  // 4. ROUTE: Download Final Report
  // ✨ MEMORY FIX 2: Stream data chunk-by-chunk to avoid Out of Memory crashes
  server.on("/download", HTTP_GET, []() {
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/csv", "");
    
    // Send the header
    server.sendContent("ID,Name,School,Status,Time In\n");
    
    for (size_t i = 0; i < attendeeList.size(); i++) {
      // Send piece by piece instead of adding Strings together!
      server.sendContent(attendeeList[i].id);
      server.sendContent(",");
      server.sendContent(attendeeList[i].name);
      server.sendContent(",");
      server.sendContent(attendeeList[i].school);
      server.sendContent(",");
      
      if (attendeeList[i].checkedIn) {
        server.sendContent("Checked-In,");
        server.sendContent(attendeeList[i].timeIn);
        server.sendContent("\n");
      } else {
        server.sendContent("Pending,-\n");
      }
    }
    server.sendContent(""); // Ends the chunked transfer
  });

  server.serveStatic("/", LittleFS, "/");
  server.begin();
  Serial.println("Server Ready.");
}

void loop() { 
  server.handleClient(); 
}
