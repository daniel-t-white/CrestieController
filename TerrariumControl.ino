//WeMOS D1 mini based vivarium controller. Monitors and controls humidity, lighting and humidity based on a schedule
//Libraries
#include <ESP8266WiFi.h>
#include <DHT.h> 
#include <NTPClient.h>
#include <WiFiUdp.h>


//Struct to hold min/max humidity and temperature and light duty cycle for each time step in schedule
struct timeStep
{
  //Start time and end time of time step
  int startHour;          
  int startMinutes;       
  int endHour;            
  int endMinutes;         

  //Target range for humidity and temperature during the time step
  float minHumidity;
  float maxHumidity;
  float temperature;


  //Light duty cycle for time step, 0-100%
  float lightIntensity;
};

//Config - Change values between *'s to match your board, network and time zone.
//*****************************************************************************************************************

//Pin Definitions, replace with correct pin connections on your board
#define Heaterpin   D2;   //Heater control pin (GPIO4)
#define DHTpin      D5;   //DHT data pin, requires +-5k resistor to VDD(3V3) (GPIO14)
#define FanPWMpin   D6;   //Fan speed control pin PWM(GPIO12)
#define LightPWMpin D7;   //Light intensity control pin PWM(GPIO13)

//DHT Sensor type, uncomment only the line that matches your DHT sensor type
#define DHTtype DHT11;
//#define DHTtype DHT22;
//#define DHTtype DHT21;

//Network variables, case sensitive, ensure SSID and Password match network that esp will be connected to exactly
const char* SSID = "";
const char* password = "";

//NTP offset
const int utcOffset = 2; //Local time offset from utc in hours

//Global constants for PWM
const uint32_t PWM_RANGE = 1023
const uint32_t PWM_FREQUENCY = 40000

//Gobal array holding schedule for lighting, heating and humidity throughout the day
//*
//Ensure that schedule covers entire 24 hour period, start time of next time step should be end time of previous
//*
//Each time step should contain variables in the following order:
//{startHour, startMinutes, endHour, endMinutes, minHumidity, maxHumidity, temperature, lightIntensity}

const timeStep schedule[] = {
  {0, 0, 8, 0, 80, 90, 20, 0}     //00:00-08:00 (second half of 20:00-08:00 night-time period)
  {8, 0, 9, 0, 70, 80, 21, 25}    //08:00-09:00 (Dawn period)
  {9, 0, 11, 0, 60, 70, 22, 60}   //09:00-11:00 (Morning period)
  {11, 0, 16, 0, 50, 60, 22.5, 100} //11:00-16:00 (Midday period)
  {16, 0, 18, 0, 50, 60, 22, 80}  //16:00-18:00 (Late Afternoon period)
  {18, 0, 19, 0, 50, 60, 21, 60}  //18:00-19:00 (Early evening period)
  {19, 0, 20, 0, 50, 60, 20.5, 25}  //19:00-20:00 (Dusk period)
  {20, 0, 24, 0, 80, 90, 20, 0}   //20:00-24:00 (first half of night period)
};
//******************************************************************************************************************
//global const to hold number of time steps in schedule
const size_t scheduleSize = sizeof(schedule)/sizeof(schedule[0]); //total elements divided by elements per row = number of rows


//NTP client object creation
WiFiUDP ntpUDP;
const long utcOffsetInSeconds = utcOffset * 3600;
NTPClient timeClient(ntpUDP, "pool.ntp.org", utcOffsetInSeconds);

//DHT Sensor object creation
DHT dht(DHTpin, DHTtype)

//Functions
timeStep getCurrentTimeStep(int currentHour, int currentMinutes)
{
  int now = currentHour*60 + currentMinutes;  //current time in minutes past midnight

  for (size_t i = 0, i < scheduleSize; i++)
  {
    //store start and end times of time step being evaluated in the form of minutes past midnight
    int start = schedule[i].startHour*60 + schedule[i].startMinutes;  
    int end = schedule[i].endHour*60 + schedule[i].endMinutes;
  
    if (now >= start && now < end)
    {
      return schedule[i];
    }
  }
}

//function to convert duty cycle percentage to corrosponding PWM level
uint32_t dutyToPWMLevel(float dutyPercent)
{
  //prevent out of range values
  if(dutyPercent < 0)
  {
    dutyPercent = 0;
  }
  if(dutyPercent > 100)
  {
    dutyPercent = 100;
  }

  //convert % to decimal then multiply by range to get corrosponding level before converting float result back to uint32.
  uint32_t level = (uint32_t)((dutyPercent/100)*PWM_RANGE);
  return level;
}

//Setup
void setup()
{
  //Open serial port, baud 115200 standard for D1 Mini.
  Serial.begin(115200);

  //Setting output pins
  pinMode(Heaterpin, OUTPUT)
  pinMode(FanPWMpin, OUTPUT);
  pinMode(LightPWMpin, OUTPUT);
  
  //Setting outputs to low to ensure nothing is turned on before intended.
  digitalWrite(Heaterpin, LOW);
  digitalWrite(FanPWMpin, LOW);
  digitalWrite(LightPWMpin, LOW);

  //Setting PWM frequency and Range
  analogWriteFrequency(PWM_FREQUENCY);
  analogWriteRange(PWM_RANGE)

  
  Serial.println();

  //Wifi intialization
  //******************************************************************************************************************
  WiFi.begin(SSID, password);

  Serial.print("Connecting to ");
  Serial.print(SSID);

  //Loop until wifi connects
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }   //no connection timeout since not using RTC module, need connection to tell time and follow schedule

  //Display local IP once connected
  Serial.println();
  Serial.print("Connected, Local IP address: ");
  Serial.println(WiFi.localIP());
  //******************************************************************************************************************

  //Start and intialize DHT sensor
  dht.begin();
  //Start and intialize time client
  timeClient.begin();
}
//End setup

//Main loop
void loop() {
  //Get update from NTP server at the start of every loop
  timeClient.update();
  //Update current hour and minutes at start of loop
  int currentHour = timeClient.getHours();
  int currentMinutes = timeClient.getMinutes();

  //Update current DHT readings
  float currentHumidity = dht.readHumidity();
  float currentTemp = dht.readTemperature();

  //Get correct schedule time step and settings
  timeStep currentTimeStep = getCurrentTimeStep(currentHour, currentMinutes);

  //Setting fan speed based on Humidity
  if(currentHumidity <= currentTimeStep.minHumidity)  //humidity low, fans on minimum to keep air circulation.
  {
    analogWrite(FanPWMpin, dutyToPWMLevel(10));       //10% duty cycle to prevent heat buildup from lights and ensure circulation
  }
  else if(currentHumidity <= currentTimeStep.maxHumidity) //humidity in optimal range, fans on medium speed to give good circulation
  {
    analogWrite(FanPWMpin, dutyToPWMLevel(30))        
  }
  else                                                //humidity high, increase fan speed
  {
    analogWrite(FanPWMpin, dutyToPWMLevel(80))        //set as high as possible without being too noisy
  }

  //Heater control, only heating during the day.
  //ensure the heater has its own thermostat/is self regulating to prevent overheating in case of sensor failure
  if(currentTimeStep.lightIntensity >= 0) //ensuring that heater is only on while lights are o
  {
    if(currentTemp =< currentTimeStep.temperature)
    {
      digitalWrite(HeaterPin, HIGH);
    }
    else(currentTemp <= currentTimeStep.temperature)
    {
      digitalWrite(HeaterPin, LOW);
    }
  }
  
  //Set light intensity
  analogWrite(LightPWMPin, dutyToPWMLevel(currentTimeStep.lightIntensity));

  Serial.print("Humidity: ");
  Serial.print(currentHumidity);
  Serial.println("%");
  Serial.print("Temperature: ");
  Serial.print(currentTemperature);
  Serial.println("C");
  Serial.print("Light Duty Cycle: ");
  Serial.println(currentTimeStep.lightIntensity);
  delay(1000);

}



