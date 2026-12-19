/* Constantes pour cadran UK */
int needToPrint = 0;
int count;
int lastState = LOW;
int trueState = LOW;
long unsigned int lastStateChangeTime = 0;
int cleared = 0;
long unsigned int dialHasFinishedRotatingAfterMs = 100;
long unsigned int debounceDelay = 10;

int volume = 0;
int lastVolume = -1;
#define IS_RP2040 true


//#if !IS_RP2040  // Using a soft serial port
//#include <SoftwareSerial.h>
//SoftwareSerial softSerial(/*rx =*/9, /*tx =*/10);
//#define mySoftwareSerial softSerial
//#else
#define mySoftwareSerial Serial1
//#endif
//#define mySoftwareSerial Serial1

DFRobotDFPlayerMini myDFPlayer;
int numberSpecified = -1;
unsigned long timeSinceLastIntroPlay = 0;
int phoneStatus = 0;
int audioFilesCount = 0;
bool currentState = 0;

bool isFirstPlaySinceHangUp = true;

int dialedNumbers[DIALED_NUMBERS_MAX] = {};
int dialedIndex = 0;

int numberDialed = -1;
int finalDialedNumber = 0;
int randomFileToPlay = 0;

// Cadran FR
#define PIN_PULSE D10
#define PIN_HANG D3
#ifndef PIN_VOLUME
#define PIN_VOLUME D0 /* Nouvelle carte : D0. Anciennes cartes : définir PIN_VOLUME D1 dans le .ino */
#endif

#ifndef ENABLE_RING
#define ENABLE_RING false  //A activer quand la carte sonnerie est branchée
#endif

// Carte sonnerie
#define PIN_RING_IN1 D2
#define PIN_RING_IN2 D9

// Cadran UK
//#define PIN_PULSE 2
//#define PIN_HANG 3

#ifndef STORAGE_DEVICE
#define STORAGE_DEVICE 1  //2 pour SD, 1 pour USB
#endif

#ifndef VOLUME_HANDLING
#define VOLUME_HANDLING false  //A activer pour avoir la gestion du volume sur le PIN PIN_VOLUME
#endif

#ifndef USE_KEYPAD
#define USE_KEYPAD false  //A activer pour gérer un téléphone S63 à touches
#endif

#ifndef KEYPAD_ROWS_NUMBER
#define KEYPAD_ROWS_NUMBER 4
#endif

#ifndef KEYPAD_COLS_NUMBER
#define KEYPAD_COLS_NUMBER 3
#endif

#ifndef KEYPAD_REVERSED_MATRIX
#define KEYPAD_REVERSED_MATRIX false
#endif

/* Types de cadran : des nombres et non des chaînes, pour que la comparaison avec == soit fiable */
#define DIALER_TYPE_ROTARY 1
#define DIALER_TYPE_KEYPAD 2

#ifndef DIALER_TYPE
#define DIALER_TYPE DIALER_TYPE_ROTARY
#endif

#ifndef RANDOM_PLAY_ON_HANG
#define RANDOM_PLAY_ON_HANG false
#endif

#ifndef RANDOM_PLAY_ON_HANG_START_ON_TRACK
#define RANDOM_PLAY_ON_HANG_START_ON_TRACK -1
#endif

#ifndef RANDOM_IN_FOLDER_BY_DIAL_NUMBER
#define RANDOM_IN_FOLDER_BY_DIAL_NUMBER false
#endif

#ifndef MAX_VOLUME
#define MAX_VOLUME 30
#endif

#ifndef USE_SOFTWARE_RANDOM
#define USE_SOFTWARE_RANDOM false
#endif

#define I2CADDR 0x20


const byte ROWS = KEYPAD_ROWS_NUMBER;  //four rows
const byte COLS = KEYPAD_COLS_NUMBER;  //three columns
#if KEYPAD_REVERSED_MATRIX == false
char keys[ROWS][COLS] = {
  { '1', '2', '3' },
  { '4', '5', '6' },
  { '7', '8', '9' },
  { '*', '0', '#' }
};
#else
char keys[ROWS][COLS] = {
  { '#', '0', '*' },
  { '9', '8', '7' },
  { '6', '5', '4' },
  { '3', '2', '1' }
};
#endif
byte rowPins[ROWS] = { 4, 3, 2, 1 };  //connect to the row pinouts of the keypad
byte colPins[COLS] = { 7, 6, 5 };
