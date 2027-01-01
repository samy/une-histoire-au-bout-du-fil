/* Bibliothèques requises */
#include <Bounce2.h>
#include "RotaryDial2.h"
#include <Keypad_MC17.h>
#include <Wire.h>
#include <Keypad.h>
#include "DFRobotDFPlayerMini.h" /* Lecteur MP3 */
#include <LibPrintf.h>


// Fonctionnalités
#define INTRO_ENABLE false /* Pour activer le message au décrochage  */
#define INTRO_DELTA 1      /* Temps minimal en secondes entre deux diffusions du message de décrochage */

#define DIALER_ENABLE true                /* Pour activer le clavier */
#define DIAL_RANDOM false                 /* Si le cadran doit lire au hasard */
#define DIALER_TYPE DIALER_TYPE_ROTARY    /* Type : DIALER_TYPE_KEYPAD clavier à touches, DIALER_TYPE_ROTARY cadran rotatif */
#define DIALER_COUNTRY "FR"               /* FR pour cadrans français, UK pour britanniques */
#define DIALED_NUMBERS_MAX 2              /* Nombre maximal de numéros (1 : 10 chiffres, 2 : 100 chiffres, etc) */
#define STORAGE_DEVICE DFPLAYER_DEVICE_SD /* Support de stockage: DFPLAYER_DEVICE_SD pour SD, DFPLAYER_DEVICE_U_DISK pour clé USB */
#define LED_ENABLE false                  /* Activation de la LED d'indication de fonctionnement */
#define LED_PIN D0                        /* Gestion de la LED (attention : sur la nouvelle carte, D0 sert au potentiomètre) */
#define USE_BOUNCE_INSTEAD_OF_DIRECT 0    /* Pour des systèmes de raccrochage un peu sensibles */
#define ENABLE_RING false                 /* Activation de la carte sonnerie (RING_IN1 sur D2, RING_IN2 sur D9) */

#define KEYPAD_REVERSED_MATRIX false

#define RANDOM_PLAY_ON_HANG true             /* Activation du mode Lecture automatique et aléatoire au décrochage de l'appareil */
#define RANDOM_PLAY_ON_HANG_START_ON_TRACK 1 /* En mode aléatoire, le numéro du morceau joué au démarrage */
#define RANDOM_PLAY_AFTER_AUDIO true          /* Quand un audio se termine, en enchaîner un autre au hasard (jamais celui qui vient d'être joué) */
#define RANDOM_PLAY_AFTER_AUDIO_DELAY 2       /* Silence en secondes avant cet audio enchaîné (décimales possibles : 0.5) */

#define VOLUME_HANDLING true /* Activation de la molette de volume branchée sur le PIN PIN_VOLUME */
#define MAX_VOLUME 30        /* Volume maximal quand la molette est au maximum */

#define HANG_REVERSE false /* Inversion du raccrochage, selon les appareils */

// Gestion bouton supplémentaire
#define EXTRA_HANG false        /* Activation du bouton secondaire pour le raccrochage */
#define EXTRA_HANG_PIN A2       /* PIN du bouton supplémentaire de raccrochage */
#define EXTRA_HANG_REVERSE true /* Si le fonctionnement de ce bouton supplémentaire est inversé */

#define RANDOM_IN_FOLDER_BY_DIAL_NUMBER false       /* Permet de jouer en aléatoire les fichiers du dossier indiqué par le cadran */
#define RANDOM_IN_FOLDER_BY_DIAL_NUMBER_INTRO false /* Permet de jouer une intro si RANDOM_IN_FOLDER_BY_DIAL_NUMBER est activé */


// Inclusion des valeurs par défaut pour celles q ui n'ont pas été personnalisées ci-dessus
#include "Variables.h"

Keypad_MC17 keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS, I2CADDR);

// "Bouton" utilisé pour gérer le décrochage
Bounce2::Button button = Bounce2::Button();

/* Nombre de fichiers audio sur le support, ou -1 si le DFPlayer ne donne pas de réponse exploitable.
   Un message en attente (carte en ligne, ACK perdu...) serait lu à la place de la réponse : on vide donc avant de demander, et on réessaie. */
int countAudioFiles() {
  int filesCount = -1;
  for (int i = 0; i < 5; i++) {
    while (myDFPlayer.available()) {
      myDFPlayer.read();
    }
    myDFPlayer._isSending = false;  // N'attend plus un ACK perdu

    filesCount = myDFPlayer.readFileCounts(STORAGE_DEVICE);
    if (filesCount > 0) {
      return filesCount;
    }

    Serial.print("Comptage KO, type=");
    Serial.print(myDFPlayer._handleType);
    Serial.print(" valeur=");
    Serial.println(myDFPlayer._handleParameter);
    delay(300);
  }
  return filesCount;
}

/* Dernier numéro tiré au hasard, au décrochage ou à l'enchaînement (0 : aucun tirage depuis la mise sous tension) */
int lastRandomFileNumber = 0;

/* Comme random(minValue, maxValue), mais ne renvoie jamais "previous", sauf s'il n'y a qu'une valeur possible.
   On tire parmi une valeur de moins, puis on décale d'un cran à partir de "previous" : pas de boucle, et les autres valeurs gardent toutes la même chance. */
int randomExcept(int minValue, int maxValue, int previous) {
  if (maxValue - minValue < 2 || previous < minValue || previous >= maxValue) {
    return random(minValue, maxValue);
  }
  int value = random(minValue, maxValue - 1);
  return value >= previous ? value + 1 : value;
}

/* Enchaînement (RANDOM_PLAY_AFTER_AUDIO) : heure du dernier lancement d'audio, et droit d'enchaîner quand il se termine
   (non après l'intro, qui attend un numéro, ni après randomAll(), où le DFPlayer enchaîne déjà tout seul) */
unsigned long lastPlayStartTime = 0;
bool canChainAfterPlay = false;

/* Audio terminé dont on attend la fin du silence avant d'enchaîner (0 : aucun), et heure de sa fin */
int chainAfterFileNumber = 0;
unsigned long chainSilenceStartTime = 0;

/* Le DFPlayer envoie souvent son message de fin en double : vrai si la même fin a déjà été reçue il y a moins d'une seconde */
bool isDuplicateFinish(int fileNumber) {
  static int previousFileNumber = 0;
  static unsigned long previousTime = 0;
  bool isDuplicate = fileNumber == previousFileNumber && millis() - previousTime < 1000;
  previousFileNumber = fileNumber;
  previousTime = millis();
  return isDuplicate;
}

/* À appeler juste après chaque lancement d'audio */
void notePlayStart(bool canChain) {
  lastPlayStartTime = millis();
  canChainAfterPlay = canChain;
  chainAfterFileNumber = 0;
}

/* Démarre le silence après la fin de "finishedFileNumber" (numéro global sur la carte, donné par le DFPlayer) */
void startChainSilence(int finishedFileNumber) {
  /* Le DFPlayer envoie souvent son message de fin en double : juste après un lancement, il concerne l'audio précédent */
  if (!canChainAfterPlay || millis() - lastPlayStartTime < 1000) {
    return;
  }
  /* Il faut au moins deux fichiers pour en jouer un différent (0 ou -1 : comptage en échec) */
  if (audioFilesCount < 2) {
    return;
  }
  canChainAfterPlay = false;  // Un doublon du message de fin ne relance pas le silence
  chainAfterFileNumber = finishedFileNumber;
  chainSilenceStartTime = millis();
}

/* Le cadran est en train de tourner */
bool isDialInProgress() {
  if (strcmp(DIALER_COUNTRY, "UK") == 0) {
    return needToPrint;
  }
  return RotaryDial2::isDialing();
}

/* Une fois le silence écoulé, joue un audio au hasard, différent de celui qui vient de se terminer.
   Appelée à chaque tour de loop(), sans delay() : le cadran et le raccrochage restent pris en compte pendant le silence */
void playRandomAfterSilence() {
  if (chainAfterFileNumber == 0) {
    return;
  }
  /* Un numéro est commencé : c'est lui qui sera joué */
  if (dialedIndex > 0) {
    chainAfterFileNumber = 0;
    return;
  }
  if (isDialInProgress() || millis() - chainSilenceStartTime < (unsigned long)(RANDOM_PLAY_AFTER_AUDIO_DELAY * 1000)) {
    return;
  }

  lastRandomFileNumber = randomExcept(1, audioFilesCount + 1, chainAfterFileNumber);
  Serial.print("Random play after audio ");
  Serial.print(chainAfterFileNumber);
  Serial.print(": ");
  Serial.println(lastRandomFileNumber);
  myDFPlayer.play(lastRandomFileNumber);
  notePlayStart(true);
}

void setup() {
  /* Optionnel: carte sonnerie. Commandes à 0 dès la mise sous tension pour que la haute tension reste coupée */
  if (ENABLE_RING) {
    pinMode(PIN_RING_IN1, OUTPUT);
    digitalWrite(PIN_RING_IN1, LOW);
    pinMode(PIN_RING_IN2, OUTPUT);
    digitalWrite(PIN_RING_IN2, LOW);
  }

  /* Laisse le DFPlayer démarrer avant de lui parler */
  delay(3000);

  pinMode(PIN_HANG, INPUT_PULLUP);
  button.attach(PIN_HANG, INPUT_PULLUP);
  button.interval(5);
  /* L'état "pressé" correspond au combiné raccroché, comme dans la lecture directe de isHangedUp() */
  button.setPressedState(HANG_REVERSE ? LOW : HIGH);

  /* Initialisation du hasard avec le générateur matériel du RP2040, sinon le tirage est le même à chaque démarrage */
  randomSeed(rp2040.hwrand32());

  /* Optionnel: Gestion du volume */
  if (VOLUME_HANDLING) {
    pinMode(PIN_VOLUME, INPUT);
  }

  /* Optionnel: LED d'indication de fonctionnement */
  if (LED_ENABLE) {
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, HIGH);
  }

  /* Optionnel: 2e dispositif de raccrochage */
  if (EXTRA_HANG) {
    pinMode(EXTRA_HANG_PIN, INPUT_PULLUP);
  }

  /* Connexion série pour la remontée d'informations au PC */
  Serial.begin(9600);

  /* Connexion série pour la communication avec le DFPlayer */
  mySoftwareSerial.begin(9600);

  /* Gestion du clavier */
  if (DIALER_ENABLE) {
    /* Clavier à touches */
    if (DIALER_TYPE == DIALER_TYPE_KEYPAD) {
      Wire.begin();  // now needed
      keypad.begin();
    } else {
      /* Cadran rotatif */
      RotaryDial2::setup(PIN_PULSE, DIALED_NUMBERS_MAX);
    }
  }

  /* Connexion au DFPlayer : nouvel essai toutes les 5 s tant qu'il ne répond pas (carte SD lente, DFPlayer pas prêt...) */
  while (!myDFPlayer.begin(mySoftwareSerial, true, true)) {
    Serial.println("DFPlayer not responding, retrying in 5 s");
    delay(5000);
  }
  Serial.println("Starting successfully");

  myDFPlayer.outputDevice(STORAGE_DEVICE);
  myDFPlayer.pause();

  /* Laisse le DFPlayer lire la carte SD (ou la clé USB) avant de compter les fichiers */
  delay(3000);
  audioFilesCount = countAudioFiles();
  printSettingsToConsole();

  myDFPlayer.volume(MAX_VOLUME);
}

void loop() {
  /* Optionnel: Actualisation du volume */
  if (VOLUME_HANDLING) {

    int volume = getVolume();

    /* lastVolume vaut -1 seulement au premier tour ; en butée basse (0), on ne renvoie plus le volume à chaque tour */
    if (lastVolume < 0 || abs(lastVolume - volume) > 30) {
      lastVolume = volume;

      delay(200);
      Serial.print("Volume changed to ");
      Serial.println(map(volume, 0, 1023, 0, MAX_VOLUME));
      myDFPlayer.volume(map(volume, 0, 1023, 0, MAX_VOLUME));
      delay(100);
    }
  }
  int finishedFileNumber = 0;  // Audio qui vient de se terminer (0 : aucun)
  if (myDFPlayer.available()) {
    uint8_t type = myDFPlayer.readType();
    int value = myDFPlayer.read();
    if (type != DFPlayerPlayFinished) {
      printDetail(type, value);  //Print the detail message from DFPlayer to handle different errors and states.
    } else if (!isDuplicateFinish(value)) {
      printDetail(type, value);
      finishedFileNumber = value;
    }
  }
  button.update();

  /* Si le téléphone est raccroché, on stoppe la lecture du MP3 (il n'a pas de véritable stop() et on passe à l'itération suivante */
  if (isHangedUp() || (EXTRA_HANG && isExtraHangedUp())) {

    Serial.println("Offline");
    delay(200);
    if (phoneState != HUNG_UP) {
      myDFPlayer.pause();
    }

    phoneState = HUNG_UP;
    dialedIndex = 0;
    numberDialed = -1;
    /* On oublie les impulsions du cadran reçues avant ou pendant le raccrochage, sinon elles seraient lues comme un chiffre au décroché suivant */
    if (DIALER_ENABLE && DIALER_TYPE == DIALER_TYPE_ROTARY) {
      RotaryDial2::reset();
    }
    chainAfterFileNumber = 0;
    return;
  } else {
    /* Premier tour après le décroché */
    if (phoneState == HUNG_UP) {
      myDFPlayer.available();

      delay(300);
      /* Si l'option de lecture aléatoire au décrochage est activée, on joue un audio au hasard
      le changement de phoneState évite qu'il soit joué plusieurs fois */
      if (RANDOM_PLAY_ON_HANG) {
        if (RANDOM_PLAY_ON_HANG_START_ON_TRACK != -1) {
          Serial.print("Play on start: track ");
          Serial.println(RANDOM_PLAY_ON_HANG_START_ON_TRACK);
          myDFPlayer.play(RANDOM_PLAY_ON_HANG_START_ON_TRACK);
        } else {
          int randomFileNumber = randomExcept(1, audioFilesCount + 1, lastRandomFileNumber); /* random() exclut la borne haute */
          lastRandomFileNumber = randomFileNumber;
          Serial.print("Random play on start:");
          Serial.println(randomFileNumber);

          myDFPlayer.play(randomFileNumber);
        }
        notePlayStart(true);
      } else {
        Serial.println("No random");
      }
      numberDialed = -1;
      dialedIndex = 0;
      phoneState = OFF_HOOK;

      /* Le message d'intro ne se joue qu'au décroché */
      if (needToPlayIntro()) {
        Serial.println("Playing intro");
        playIntro();
      }
    }
  }
  if (DIALER_ENABLE) {
    numberDialed = -1;
    if (DIALER_TYPE == DIALER_TYPE_KEYPAD) {
      char key = keypad.getKey();
      if (key) {
        numberDialed = convertKeypadToInt(key);
      }
    } else {
      /* Si un numéro a été composé sur le téléphone, on le stocke */
      if (strcmp(DIALER_COUNTRY, "FR") == 0) {
        if (RotaryDial2::available()) {

          delay(200);
          numberDialed = RotaryDial2::read();
        }
      }
      if (strcmp(DIALER_COUNTRY, "UK") == 0) {
        numberDialed = getUkRotaryDialerNumber();
      }
    }

    /* Si un numéro a été composé, alors on joue le MP3 correspondant */
    if (numberDialed != -1) {
      myDFPlayer.pause();

      dialedIndex++;

      /* Stockage des numéros composés */
      if (dialedIndex <= DIALED_NUMBERS_MAX) {
        dialedNumbers[dialedIndex - 1] = numberDialed;
        numberDialed = -1;
        if (dialedIndex < DIALED_NUMBERS_MAX) {
          return;
        }
      }
      if (dialedIndex > DIALED_NUMBERS_MAX) {
        dialedIndex = 0;
        numberDialed = -1;
        return;
      }
      for (int i = 0; i < dialedIndex; i++) {
        finalDialedNumber = finalDialedNumber * 10 + dialedNumbers[i]; /* 1 puis 2 donne 12 */
        dialedNumbers[i] = 0;
      }
      dialedIndex = 0;
      myDFPlayer.pause();
      if (DIAL_RANDOM) {
        finalDialedNumber = random(1, audioFilesCount + 1);
        myDFPlayer.available();
        delay(300);
        Serial.print("randomDialedNumber=");
        Serial.println(finalDialedNumber);
        myDFPlayer.randomAll();
        notePlayStart(false);
      } else {
        Serial.print("finalDialedNumber=");
        Serial.println(finalDialedNumber);
        if (RANDOM_IN_FOLDER_BY_DIAL_NUMBER) {
          Serial.println("RANDOM_IN_FOLDER_BY_DIAL_NUMBER");
          /* Nombre de fichiers du dossier composé, lu au moment de l'appel (dossiers 01 à 99 ; le 0 seul vaut 10) */
          int filesInFolder = 0;
          if (finalDialedNumber >= 1 && finalDialedNumber <= 99) {
            filesInFolder = myDFPlayer.readFileCountsInFolder(finalDialedNumber);
          }
          Serial.print("How many files in this folder ? ");
          Serial.println(filesInFolder);
          if (filesInFolder <= 0) {
            Serial.print("Folder empty or missing: ");
            Serial.println(finalDialedNumber);
            numberDialed = -1;
            finalDialedNumber = 0;
            return;
          }
          //random excludes the last value so we add +1
          randomFileToPlay = random(1, filesInFolder + 1);

          // if (RANDOM_IN_FOLDER_BY_DIAL_NUMBER_INTRO) {
          //   Serial.print("Intro from folder ");
          //   Serial.println(finalDialedNumber);
          //   myDFPlayer.playMp3Folder(finalDialedNumber);
          // }
          // Serial.println(myDFPlayer.readState());
          // //myDFPlayer.playFolder(finalDialedNumber, randomFileToPlay);


          Serial.print("File played from folder ");
          Serial.print(finalDialedNumber);
          Serial.print(" : #");
          Serial.println(randomFileToPlay);
          myDFPlayer.playFolder(finalDialedNumber, randomFileToPlay);
        } else {
          myDFPlayer.playMp3Folder(finalDialedNumber);
        }
        notePlayStart(true);
      }

      numberDialed = -1;
      finalDialedNumber = 0;
      return;
    }

    /* Quand un audio se termine, on en enchaîne un autre après un silence */
    if (RANDOM_PLAY_AFTER_AUDIO) {
      if (finishedFileNumber > 0) {
        startChainSilence(finishedFileNumber);
      }
      playRandomAfterSilence();
    }
  } else {
    /* Si le lecteur n'est pas actuellement en train de jouer */
    if (myDFPlayer.readState() == 514 || myDFPlayer.readState() == 512) {
      delay(1000);

      myDFPlayer.randomAll();
    }
    delay(1000);
  }
}

/* Récupération de l'état de décroché/raccroché */
bool isHangedUp() {
  if (USE_BOUNCE_INSTEAD_OF_DIRECT) {
    return button.isPressed(); /* état courant, et non le front de passage */
  }
  return (HANG_REVERSE ? 0 : 1) == digitalRead(PIN_HANG);
}
/* Récupération de l'état de décroché/raccroché */
bool isExtraHangedUp() {
  return (EXTRA_HANG_REVERSE ? 0 : 1) == digitalRead(EXTRA_HANG_PIN);
}

/* Détermination de la nécessité de jouer le message d'intro */
bool needToPlayIntro() {
  if (!INTRO_ENABLE) {
    return false;
  }
  /* Si l'écart entre le compteur de temps actuel et la dernière lecture de l'introduction dépasse l'intervalle qu'on a configuré,
    et que le téléphone était décroché avant
    on joue l'intro */
  if (timeSinceLastIntroPlay == 0 || (millis() - timeSinceLastIntroPlay) > INTRO_DELTA * 1000) {
    return true;
  }
  return false;
}

/* Diffusion du message d'introduction */
void playIntro() {
  timeSinceLastIntroPlay = millis();

  delay(1000);                 /* On laisse aux utilisateurs le temps de décrocher */
  myDFPlayer.playMp3Folder(0); /* L'intro est stockée dans le fichier commençant par 0000 dans le dossier MP3 */
  notePlayStart(false);
}

int getUkRotaryDialerNumber() {
  int reading = digitalRead(PIN_PULSE);
  int numberDialed = -1;
  if ((millis() - lastStateChangeTime) > dialHasFinishedRotatingAfterMs) {
    if (needToPrint) {
      // if it's only just finished being dialed, we need to send the number down the serial
      // line and reset the count. We mod the count by 10 because '0' will send 10 pulses.
      numberDialed = count % 10;
      needToPrint = 0;
      count = 0;
    }
  }

  if (reading != lastState) {
    lastStateChangeTime = millis();
  }
  if ((millis() - lastStateChangeTime) > debounceDelay) {
    // debounce - this happens once it's stablized
    if (reading != trueState) {
      // this means that the switch has either just gone from closed->open or vice versa.
      trueState = reading;
      if (trueState == HIGH) {
        // increment the count of pulses if it's gone high.
        count++;
        needToPrint = 1;  // we'll need to print this number (once the dial has finished rotating)
      }
    }
  }
  lastState = reading;
  return numberDialed;
}

long getVolume() {
  return analogRead(PIN_VOLUME);
}
int convertKeypadToInt(char key) {
  return key - '0';
}

void printDetail(uint8_t type, int value) {
  switch (type) {
    case TimeOut:
      Serial.println(F("Time Out!"));
      break;
    case WrongStack:
      Serial.println(F("Stack Wrong!"));
      break;
    case DFPlayerCardInserted:
      Serial.println(F("Card Inserted!"));
      break;
    case DFPlayerCardRemoved:
      Serial.println(F("Card Removed!"));
      break;
    case DFPlayerCardOnline:
      Serial.println(F("Card Online!"));
      break;
    case DFPlayerPlayFinished:
      Serial.print(F("Number:"));
      Serial.print(value);
      Serial.println(F(" Play Finished!"));
      break;
    case DFPlayerError:
      Serial.print(F("DFPlayerError:"));
      switch (value) {
        case Busy:
          Serial.println(F("Card not found"));
          break;
        case Sleeping:
          Serial.println(F("Sleeping"));
          break;
        case SerialWrongStack:
          Serial.println(F("Get Wrong Stack"));
          break;
        case CheckSumNotMatch:
          Serial.println(F("Check Sum Not Match"));
          break;
        case FileIndexOut:
          Serial.println(F("File Index Out of Bound"));
          break;
        case FileMismatch:
          Serial.println(F("Cannot Find File"));
          break;
        case Advertise:
          Serial.println(F("In Advertise"));
          break;
        default:
          break;
      }
      break;
    default:
      break;
  }
}

const char* boolToEnabled(int value) {
  return value ? "enabled" : "disabled";
}

void printSettingsToConsole() {
  Serial.println();
  Serial.println("# Settings summary");
  printf("* Intro : %s\n", boolToEnabled(INTRO_ENABLE));
  if (INTRO_ENABLE) {
    printf("  * Delay after intro plays a new time : %d seconds\n", INTRO_DELTA);
  }
  printf("* Reversed hang : %s\n", boolToEnabled(HANG_REVERSE));

  printf("* Dialer : %s\n", boolToEnabled(DIALER_ENABLE));
  if (DIALER_ENABLE) {
    if (DIAL_RANDOM) {
      printf("  * Random mode: %s\n", boolToEnabled(DIAL_RANDOM));
    } else {
      printf("  * Max numbers: %d\n", int(pow(10, DIALED_NUMBERS_MAX)));
    }
    printf("  * Type: %s\n", DIALER_TYPE == DIALER_TYPE_KEYPAD ? "keypad" : "rotary");
    if (DIALER_TYPE == DIALER_TYPE_KEYPAD) {
      printf("  * Matrix reversed: %s\n", boolToEnabled(KEYPAD_REVERSED_MATRIX));
    }
    printf("  * Country: %s\n", DIALER_COUNTRY);
  }
  printf("* Storage type : %s\n", STORAGE_DEVICE == DFPLAYER_DEVICE_U_DISK ? "USB" : "SD");
  printf("  * Audio files count: %d\n", audioFilesCount);
  printf("* Ring board : %s\n", boolToEnabled(ENABLE_RING));
  printf("* LED : %s\n", boolToEnabled(LED_ENABLE));
  if (LED_ENABLE) {
    printf("  * LED pin: %d\n", (int)LED_PIN);
  }
  printf("* Volume handling : %s\n", boolToEnabled(VOLUME_HANDLING));
  if (VOLUME_HANDLING) {
    printf("  * Max volume: %d\n", MAX_VOLUME);
  }
  printf("* Random play on hang : %s\n", boolToEnabled(RANDOM_PLAY_ON_HANG));
  if (RANDOM_PLAY_ON_HANG && -1 != RANDOM_PLAY_ON_HANG_START_ON_TRACK) {
    printf("  * First track on hang: %d\n", RANDOM_PLAY_ON_HANG_START_ON_TRACK);
  }
  printf("* Random play after audio : %s\n", boolToEnabled(RANDOM_PLAY_AFTER_AUDIO));
  if (RANDOM_PLAY_AFTER_AUDIO) {
    printf("  * Silence before next audio: %d ms\n", int(RANDOM_PLAY_AFTER_AUDIO_DELAY * 1000));
  }
  if (EXTRA_HANG) {
    printf("* Use extra hang switch : %s\n", boolToEnabled(EXTRA_HANG));
    printf("  * Pin: %d\n", (int)EXTRA_HANG_PIN);
    printf("  * Reversed: %s\n", boolToEnabled(EXTRA_HANG_REVERSE));
  }

  //Extra settings
  if (USE_BOUNCE_INSTEAD_OF_DIRECT) {
    printf("* Use bounce instead of direct switch handling : %s\n", boolToEnabled(USE_BOUNCE_INSTEAD_OF_DIRECT));
  }


  Serial.println();
}