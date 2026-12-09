// Libraries
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <MFRC522.h>
#include <Adafruit_GFX.h> 
#include <Adafruit_SSD1306.h>
#include <Adafruit_Sensor.h> 
#include <Adafruit_BMP280.h>
#include <SD.h> // (Kyle) SD card library used for data logging (lab 5)
#include <WiFi.h> // (Kyle) WiFi library used for web server (lab 7)
#include <WebServer.h> // (Kyle) lets the esp32 answer browser requests (lab 7)
#include <ArduinoJson.h>

// Global variables
//PINS DETERMINED
#define RFID_SDA 5
#define RFID_SCK 18
#define RFID_MOSI 23
#define RFID_MISO 19
#define RFID_RST 27
#define POT_PIN 34 
#define GREEN_LED 25
#define RED_LED 26
#define HELP_BUTTON 32 // (Kyle) help button pin (lab 10 with input_pullup)
#define SCREEN_WIDTH 128 
#define SCREEN_HEIGHT 64
#define OLED_CLK 18
#define OLED_DIN 23
#define OLED_CS 13
#define OLED_RST 16
#define OLED_DC 14
#define FAN_PIN 33 //DO NOT CONNECT FAN DIRECTLY TO ESP32, CAN SHORT IT, USE DRIVER CONTROL COMPONENT IN KIT, REQUIRES BATTERY


//millis Timers:
unsigned long lastScanTime = 0;
unsigned long Start = 0;
unsigned long Time = 0;
unsigned long lastblinktime = 0;
unsigned long lasttemptime = 0;

MFRC522 rfid(RFID_SDA, RFID_RST); //RFID initialization
String authorizedUIDs[] = {"9C 2B 4D 05", "6D 16 F7 05"}; //authorized UIDs to be changed if neccessary
int numAuthorized = 2; //Nb of authorized UIDs
bool roomOccupied = false;
bool indicatorOn = false;
bool blinking = false;
//Sets previous UID reading
String lastUID = "";

//FOR OLED DISPLAY
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &SPI, OLED_DC, OLED_RST, OLED_CS); // Updated this line to Lab 8's line so it shares the same SPI bus as the RFID reader, using the same pins for SCK and MOSI.

//FOR BMP SENSOR
//BMP SENSOR ARRAY
float tempreading[10];
//BMP sensor variables:
int tempindex = 0; //Tracks current position
int readingcount = 0; //Tracks how many readings I have so far
//BMP sensor initialization
Adafruit_BMP280 bmp; 
//BMP average temperature variable
float avgtemp = 0;

 // Fan speed variable
 int fanLevel = 0; // current fan PWM duty cycle (0-255) read by handleData function for /data page (lab 12 PWM duty cycle)
 

// Events and Status Byte
// Sources: Lecture 2, Lab 2 and Lab 3 (bit masks and bitwise operators)
// Lecture 8 and Lab 10 (interrupt, flag pattern, millis() timers)
 // Status Byte Bit Masks
  const byte OCCUPIED_MASK = 0b00000001; // Bit 0: Room occupied
  const byte TOO_HOT_MASK = 0b00000010; // Bit 1: Room too hot
  const byte HELP_MASK = 0b00000100; // Bit 2: Help button pressed

  byte statusByte = 0; // Status byte starting value = 0 (all bits are 0, meaning room is free, temperature is normal, and help button is not pressed)
  byte lastPrintedStatus = 0; // Last printed status byte value

 // Help button variables: volatile because they change inside the ISR (Lab 10, Lecture 8)
  volatile bool helpFlag = false; // Flag to show if the help button has been pressed
  volatile unsigned long lastHelpTime = 0; // Time when the help button was pressed

 // Help button timing: millis() timer, like ALARM_TIME in Lab 10
  const unsigned long HELP_TIME = 10000; // help stays on for 10 secs
  unsigned long helpStart = 0; // help button start time when it was called

 // Data logging variables (Kyle) - Lab 5 (SD card over SPI, CSV file)
  const int chipselect = 4; // SD card CS pin 
  File dataFile; // File object for SD card

 // WiFi access point and web server (Kyle) - Lab 7
 const char* ssid="Kyle ESP32"; //WiFi SSID
 const char* password="kyle123!"; //WiFi password

 WebServer server(80); // Create a web server object that listens for HTTP request on port 80

 
// Automatic Check-out after inactivity,from the enhanced feature
// Same millis() timer pattern as the help button (Lab 10, Lecture 8)
  const unsigned long CHECKOUT_TIME = 60000; // Checkout time stays on for 10 secs
  const unsigned long WARNING_TIME = 5000; // Warning time stays on for 5 secs
  unsigned long CHECKIN_TIME = 0; // last checkIn time when it was called
  bool warningGiven = false; // Flag to show if the warning has been given



//FUNCTIONS:


// starts SD card and creates csv file - lab 5
  void startLogging() {
    Serial.println("Starting SD card..."); // Start the SD card
    if (SD.begin(chipselect) == true) { // If the SD card is found, print "SD Card Found!" to the serial monitor
      Serial.println("SD Card Found!");

    // Write the header to the CSV file if it doesn't exist
      if (SD.exists("/datalog.csv") == false) {
        dataFile = SD.open("/datalog.csv", FILE_WRITE);
        dataFile.println("Time_ms,Event");
        dataFile.close();
    }
  }
  else // If the SD card is not found, print "SD Card not found" to the serial monitor
  {
    Serial.println("SD Card not found");
  }
}


// (Kyle) Logs event to the csv file - Lab 5 (open / write / close, CSV)
// FILE_APPEND: ESP32 SD library (Espressif arduino-esp32 docs), adds to the end instead of starting over
  void logEvent(String event) { // This function logs the event to the SD card
    dataFile = SD.open("/datalog.csv", FILE_APPEND); // Open the file in append mode
    if (dataFile) { // If the file is opened successfully, write the event to the file
      dataFile.print(millis()); // Write the time in milliseconds since the program started
      dataFile.print(","); // Write a comma to separate the time and event
      dataFile.println(event); // Write the event to the file
      dataFile.close(); // Close the file
      Serial.print("Logged: "); 
      Serial.println(event); 
  }
  else 
  {
    Serial.println("Could not open datalog.csv");
  }
}


void OLEDupdate(){ //For the OLED update, parameter of avgtemp
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  if(roomOccupied){
    display.println("Room: Occupied");
    }else{
    display.println("Room: Free");
  }
  display.setCursor(0,20); //To be modified?
  display.println("Avg Temp:");
  display.print(avgtemp,1); //the 1 is to tell how much decimal is to be shown, 1 is 23.2 and 2 23.22 for example
  display.print(" C");
  display.display(); //Put the text on the screen
  }



//RFID LOGIC:
String getUID() //This functions turns the card's UID into a readable text format, used lab 9 for this also.
{
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) {
      uid = uid + "0";
    }
    uid = uid + String(rfid.uid.uidByte[i], HEX);
    if (i < rfid.uid.size - 1) {
      uid = uid + " ";
    }
  }
  uid.toUpperCase();
  return uid;
}

bool isAuthorized(String uid) { 
  for (int i = 0; i < numAuthorized; i++) {  
    if (uid == authorizedUIDs[i]) {  
      return true; 
    } 
  } 
  return false; 
}

void Startindicatortimer(unsigned long duration)
{ 
 Start = millis();
 Time = duration;
 indicatorOn = true;
}  
void allIndicatorsOff() 
{ 
  digitalWrite(GREEN_LED, LOW); 
  digitalWrite(RED_LED, LOW); 
} 


void AccessGranted() 
{

  allIndicatorsOff();
  roomOccupied = !roomOccupied; //Sets the room occupied to true
  if(roomOccupied == true){ //if room is occupied, make green LED high
    Serial.println("Room occupied!");
    logEvent("CHECKIN"); // Log the check-in event to the SD card
    digitalWrite(GREEN_LED,HIGH);
    statusByte |= OCCUPIED_MASK; //Set bit 0, links statusByte to room state
    CHECKIN_TIME = millis(); // Reset the check-in time for auto checkout
    warningGiven = false; // Reset the warning flag for auto checkout
    }else{        
      Serial.println("Room free!");
      logEvent("CHECKOUT"); // Log the check-out event to the SD card
      digitalWrite(GREEN_LED,LOW);
      statusByte &= ~OCCUPIED_MASK; //the ~ is a NOT operator, clear bit 0, links statusByte to room state
    }
    blinking = false;
    digitalWrite(RED_LED, LOW);
    indicatorOn = false;
    OLEDupdate();
}

void AccessDenied() 
{ 
  Serial.println("Unknown card detected!");
  allIndicatorsOff();
  blinking = true;
  digitalWrite(RED_LED, HIGH);
  lastblinktime = millis();
  Startindicatortimer(2000); //The RED LED will only blink for 2 second, adjust if needed
}

void Timerexpired()
{
allIndicatorsOff();
indicatorOn = false;
blinking = false;
//GREEN_LED MATCHES THE ROOM STATE
if (roomOccupied == true) {
  digitalWrite(GREEN_LED, HIGH);
  } else {
    digitalWrite(GREEN_LED, LOW);
  }
}


void onCardScanned(String uid) //Used lab 9 for this
{ 
  if (uid == lastUID && millis() - lastScanTime < 2000){  
    Serial.println("Repeat ignored"); 
    return; 
  } 
  lastUID = uid;
  lastScanTime = millis();
  Serial.print("Card UID: "); 
  Serial.println(uid); 
  if (isAuthorized(uid) == true) 
  { 
    AccessGranted(); 
  } 
  else 
  { 
    AccessDenied(); 
  } 
}


//PWM FUNCTION
void PWM(){
  int potValue = analogRead(POT_PIN);
  float setpoint = map(potValue, 0, 4095, 180, 230) / 10.0; //Map 0-4095 to 18 and 23 degree Celsius, keep 1 decimal place
  if(avgtemp > setpoint){
    statusByte |= TOO_HOT_MASK; //Set the bit
     }else{
      statusByte &= ~TOO_HOT_MASK; //Clears the bit
    }
    int fanspeed = 0; //Create a variable for the speed of the fan
    if(roomOccupied && avgtemp > setpoint){
    fanspeed = constrain((avgtemp-setpoint)* 51, 0, 255); //the 0 next to the 51 is the degree, so if it's 1, then 1*51 = 51 out of 255(20% speed)
                                                          //constrain caps the value at 255, so if there's a 5 degree difference, it will not go past 255(100% speed)                                   
     }
  fanLevel = fanspeed; // Kyle: added this line to update the global fanLevel variable with the current fan speed
  ledcWrite(FAN_PIN, fanspeed); //attach the fanspeed variable, IF ERROR, CHANGE IT TO ledcWrite(FAN_PIN, fanspeed);
}


// Event handler for help request - called from loop(), never from the ISR (flag pattern, Lab 10)
  void onHelpRequested(){
    statusByte |= HELP_MASK; // set bit to 2
    helpStart = millis(); // start the help timer
    Serial.println("Help requested!");
    logEvent("HELP"); // Log the help event to the SD card
  }


// Interrupt Service ROutines (ISRs) for the help button - lab 10, Lecture 8
  void IRAM_ATTR helpButton_ISR() {

    // Ignore presses less than 200 ms apart (debounce)
    if (millis() - lastHelpTime > 200) { 
      lastHelpTime = millis(); // Update the last help time
      helpFlag = true; // Set the help flag to true
    }
  }


// Prints the status byte as 8 binary digits - lab 2
  void printStatusByte() {
    Serial.print("Status Byte: "); // Print the status byte label
    for (int i =7; i >= 0; i--) { // Loop through each bit of the status byte from 7 to 0
      Serial.print((statusByte >> i) & 1); // Print the value of the current bit (0 or 1)
    }
    Serial.println();
  }



// this runs when someone opens /data, and sends the room data as JSON
// route handler and server.send() from lab 7; jasondocument and serializejson from lab 11
void handleData() {
  Serial.println("data route accessed"); // log to serial monitor that the /data route was accessed
  JsonDocument doc; // create a JSON document to hold the data

  if (roomOccupied == true) { // is room occupied?
    doc ["room"] = "occupied"; // Yes: add room occupied to the JSON document
  } else {
    doc ["room"] = "free"; // No: add room free to the JSON document
  }
  doc ["avg_temp"] = avgtemp; // Add average temperature to the JSON document
  doc ["fan_level"] = fanLevel; // Add fan level to the JSON document
  doc ["status_byte"] = statusByte; // Add status byte to the JSON document

  String out; // text holds the finished json
  serializeJson(doc, out); // turn the document into JSON text and put it in the out variable
  server.send(200, "application/json", out); // send it back to the client with a 200 OK and the browser knows it's JSON data
}


// Event handler for automatic check-out after inactivity - lab 3 (claer bit 0) lab 5 (logging)
 void autoCheckout() {
  roomOccupied = false; // the room is free again
  statusByte &= ~OCCUPIED_MASK; // clear bit 0
  blinking = false; // stop blinking
    digitalWrite(RED_LED, LOW); // turn off the red LED
    digitalWrite(GREEN_LED, LOW); // turn off the green LED
  Serial.print("Auto Checkout!"); // print to serial monitor that the auto checkout has occurred
  logEvent("AUTO_CHECKOUT"); // log it to the SD card
  OLEDupdate(); // show "Room: Free"
  }



//SETUP:
void setup() {
Serial.begin(115200);
SPI.begin(); //initalize SPI communication
Wire.begin(); //For I2C communication
startLogging(); // Start SD card logging
rfid.PCD_Init(); 
display.begin(SSD1306_SWITCHCAPVCC); //Starts the OLED display
delay(10);


// Wi-Fi access point - lab 7
  WiFi.softAP(ssid, password); // creates the wifi network with name/password
    Serial.print("IP address: "); 
    Serial.println(WiFi.softAPIP()); // prints the IP address of the ESP32 to the serial monitor

// Routes for the web server - lab 7
  server.on("/data", handleData); // when browser asks for /data, call handleData();

// Server start - lab 7
  server.begin(); // Start the web server
    Serial.println("Server started");


//PWM settings, IF THERE IS ERROR HERE, SWAP TWO LINES BELOW FOR ledcAttach(FAN_PIN, 5000, 8); 
ledcAttach(FAN_PIN, 5000, 8); // attach the fan pin to a PWM channel, set frequency to 5kHz and resolution to 8 bits

//For bmp sensor
 if (bmp.begin(0x76)){ 
    Serial.println("BMP280 Found at 0x76"); 
  }
 else if(bmp.begin(0x77))
 { 
    Serial.println("BMP280 Found at 0x77");
  }
  else
  {
   Serial.println("BMP280 Not found");
  }  
rfid.PCD_DumpVersionToSerial(); //prints the firmware version to serial monitor IF RFID IS PROPERLLY WIRED
pinMode(GREEN_LED, OUTPUT);
pinMode(RED_LED, OUTPUT);

// Help button setup
  pinMode(HELP_BUTTON, INPUT_PULLUP); // help button pin set to input with pullup resistor - lab 10
  attachInterrupt(digitalPinToInterrupt(HELP_BUTTON), helpButton_ISR, FALLING); // attach interrupt to help button pin, triggers on falling edge (button press)
  printStatusByte(); //show starting value of status byte

//Call OLED function to show room free and 0.0C
OLEDupdate();
}


//LOOP:
void loop() {

server.handleClient(); // check if a browser is asking for a page at every loop

//BMP SENSOR TEMPERATURE READING WITH ARRAY
if (millis() - lasttemptime >= 2000) {
  lasttemptime = millis();
  tempreading[tempindex] = bmp.readTemperature();
  tempindex++;
if (tempindex >= 10) {
  tempindex = 0;
}
//Prevents the first few reading from being averaged with 0.0 slots
if(readingcount < 10){ //Counts the number of readings, does not surpass 10
  readingcount++;
  }
  float sum = 0;
  for(int i = 0; i < readingcount; i++){
    sum = sum + tempreading[i];
    }
    avgtemp = sum/readingcount; //Takes the sum of the reading and divides it by 10
    OLEDupdate();
}


if (rfid.PICC_IsNewCardPresent() == true && rfid.PICC_ReadCardSerial() == true) 
{ 
  String uid = getUID();
  onCardScanned(uid);  
  rfid.PICC_HaltA(); //puts the card to sleep
  rfid.PCD_StopCrypto1(); //ends the authentication
}
  if (indicatorOn  == true && millis() - Start >= Time) { // Timer 
    Timerexpired(); //calls the function timer expired
  } 
  
  //BLINKING LOGIC FOR RED LED
  if(blinking == true && millis()-lastblinktime >= 300){
   lastblinktime = millis();
   digitalWrite(RED_LED,!digitalRead(RED_LED));
  }

 // Check for help button press - lab 10, Lecture 8 (flag pattern)
  if (helpFlag == true) {
    helpFlag = false; // reset the help flag
    onHelpRequested(); // call the help request handler
  }


 // Timer: help request ends after help time
  if ((statusByte & HELP_MASK) && millis() - helpStart >= HELP_TIME) // check if help time has expired
  {
    statusByte &= ~HELP_MASK; // clear the help bit
  }
 
  
 // Timer: automatic checkout with warning first - lab 10 millis timers
 if (roomOccupied == true) {
  if (warningGiven == false && millis() - CHECKIN_TIME >= CHECKOUT_TIME - WARNING_TIME) { // check if warning time has passed and warning has not been given yet
    warningGiven = true; // set the warning flag to true
    Serial.println("warning: auto checkout in 5 seconds"); // print warning message
    blinking = true; // start blinking the red LED
    lastblinktime = millis(); // reset the blink timer
  }

  if (millis() - CHECKIN_TIME >= CHECKOUT_TIME) {   // check if checkout time has passed
    autoCheckout(); // call the auto checkout handler
  }
 }


 // Print the byte only when it changes 
  if (statusByte != lastPrintedStatus){ // check if the status byte has changed since the last print
    lastPrintedStatus = statusByte; // update the last printed status byte
    printStatusByte(); // print the new status byte to the serial monitor
  }
  PWM(); //CALL THE PWM FUNCTION, SO IT LOOPS CONTINIOUSLY
}




