#include <LiquidCrystal.h>
#include <EEPROM.h>

LiquidCrystal lcd(8, 9, 10, 11, 12, 13);

// Encoder
const byte pinA  = 2;
const byte pinB  = 3;
const byte pinSW = 4;
const byte gasInValvePin = 7;
const byte gasOutValvePin = 6;

// ============================
// Parameters
// ============================
struct Settings
{
  int mode;
 
  int cycleEq1;
  int cycleGasIn;
  int cycleEq2;
  int cycleGasOut;
  int cycleCount;
 
  int gasIn1;
  int gasIn2;
  int gasIn3;
  int gasIn4;
  int gasIn5;
 
  int rampEq1;
  int rampEq2;
  int rampGasOut;
};
 
const byte EEPROM_MAGIC = 0x55;
const int EEPROM_MAGIC_ADDR = 0;
const int EEPROM_DATA_ADDR = 10;

int mode = 0;   // 0=Cycle, 1=ConcRamp

// Cycle Mode

int cycleEq1    = 10;
int cycleGasIn  = 5;
int cycleEq2    = 10;
int cycleGasOut = 5;
int cycleCount  = 3;

// Conc Ramp Mode

int gasIn1 = 10;
int gasIn2 = 20;
int gasIn3 = 30;
int gasIn4 = 40;
int gasIn5 = 50;

int rampEq1    = 10;
int rampEq2    = 10;
int rampGasOut = 5;

// ============================

const char* cycleMenu[] =
{
  "Mode",
  "Eq Time 1",
  "Gas In",
  "Eq Time 2",
  "Gas Out",
  "Cycle",
  "Start"
};

const char* rampMenu[] =
{
  "Mode",
  "Gas In 1",
  "Gas In 2",
  "Gas In 3",
  "Gas In 4",
  "Gas In 5",
  "Eq Time 1",
  "Eq Time 2",
  "Gas Out",
  "Start"
};

int cursorPos = 0;
bool editMode = false;
bool runActive = false;
bool runPaused = false;
bool longPressHandled = false;
bool buttonStartedRun = false;

unsigned long runStartedAt = 0;
unsigned long runElapsedBeforePause = 0;
unsigned long lastDisplayedSecond = 0;
unsigned long stageStartedAt = 0;
unsigned long stageElapsedBeforePause = 0;

int currentStage = 0;
int completedCycles = 0;

int lastA;
bool lastButton = HIGH;
unsigned long lastButtonTime = 0;
unsigned long buttonPressTime = 0;

// ============================

int getItemCount()
{
  if(mode == 0)
    return 7;
  else
    return 10;
}

unsigned long getRunElapsed()
{
  if(runPaused)
    return runElapsedBeforePause;

  return runElapsedBeforePause + millis() - runStartedAt;
}

int getStageCount()
{
  return mode == 0 ? 4 : 20;
}

int getStageDuration(int stage)
{
  if(mode == 0)
  {
    switch(stage)
    {
      case 0: return cycleEq1;
      case 1: return cycleGasIn;
      case 2: return cycleEq2;
      case 3: return cycleGasOut;
    }
  }
  else
  {
    int phase = stage % 4;
    int concentration = stage / 4;

    switch(phase)
    {
      case 0: return rampEq1;
      case 1:
        switch(concentration)
        {
          case 0: return gasIn1;
          case 1: return gasIn2;
          case 2: return gasIn3;
          case 3: return gasIn4;
          case 4: return gasIn5;
        }
        break;
      case 2: return rampEq2;
      case 3: return rampGasOut;
    }
  }

  return 0;
}

const char* getStageName(int stage)
{
  if(mode == 0)
  {
    switch(stage)
    {
      case 0: return "Eq Time 1";
      case 1: return "Gas In";
      case 2: return "Eq Time 2";
      case 3: return "Gas Out";
    }
  }
  else
  {
    int phase = stage % 4;
    int concentration = stage / 4 + 1;

    switch(phase)
    {
      case 0: return "Eq Time 1";
      case 1:
        switch(concentration)
        {
          case 1: return "Gas In 1";
          case 2: return "Gas In 2";
          case 3: return "Gas In 3";
          case 4: return "Gas In 4";
          case 5: return "Gas In 5";
        }
        break;
      case 2: return "Eq Time 2";
      case 3: return "Gas Out";
    }
  }

  return "Complete";
}

void setValvesOff()
{
  digitalWrite(gasInValvePin, LOW);
  digitalWrite(gasOutValvePin, LOW);
}

void applyStageValves()
{
  setValvesOff();

  if(mode == 0 && currentStage == 1)
    digitalWrite(gasInValvePin, HIGH);
  else if(mode == 0 && currentStage == 3)
    digitalWrite(gasOutValvePin, HIGH);
  else if(mode == 1 && currentStage % 4 == 1)
    digitalWrite(gasInValvePin, HIGH);
  else if(mode == 1 && currentStage % 4 == 3)
    digitalWrite(gasOutValvePin, HIGH);
}

unsigned long getStageElapsed()
{
  if(runPaused)
    return stageElapsedBeforePause;

  return stageElapsedBeforePause + millis() - stageStartedAt;
}

void drawStageStatus()
{
  unsigned long durationSeconds = (unsigned long)getStageDuration(currentStage);
  unsigned long elapsedSeconds = getStageElapsed() / 1000;
  unsigned long remainingSeconds = elapsedSeconds >= durationSeconds
    ? 0
    : durationSeconds - elapsedSeconds;

  lcd.setCursor(0, 2);
  lcd.print("Stage: ");
  lcd.print(getStageName(currentStage));
  lcd.print("   ");

  lcd.setCursor(0, 3);
  lcd.print("Left: ");
  lcd.print(remainingSeconds);
  lcd.print("      ");
}

void drawElapsedTime()
{
  unsigned long totalSeconds = getRunElapsed() / 1000;
  unsigned long totalMinutes = totalSeconds / 60;

  lcd.setCursor(0, 1);
  lcd.print("Elapsed: ");
  lcd.print(totalMinutes / 60);
  lcd.print(":");
  if(totalMinutes % 60 < 10)
    lcd.print("0");
  lcd.print(totalMinutes % 60);
  lcd.print(":");
  if(totalSeconds % 60 < 10)
    lcd.print("0");
  lcd.print(totalSeconds % 60);
}

void drawRunScreen()
{
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(mode == 0 ? "Cycle " : "Ramp ");
  lcd.print(runPaused ? "PAUSED" : "RUNNING");

  drawElapsedTime();
  drawStageStatus();
}

void startRun()
{
  if(mode == 0 && cycleCount < 1)
  {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Cycle count is 0");
    delay(700);
    drawMenu();
    return;
  }

  runActive = true;
  runPaused = false;
  runElapsedBeforePause = 0;
  runStartedAt = millis();
  lastDisplayedSecond = 0;
  stageElapsedBeforePause = 0;
  stageStartedAt = millis();
  currentStage = 0;
  completedCycles = 0;
  applyStageValves();
  drawRunScreen();
}

void stopRun()
{
  setValvesOff();
  runActive = false;
  runPaused = false;
  runElapsedBeforePause = 0;
  stageElapsedBeforePause = 0;
  drawMenu();
}

void toggleRunPause()
{
  if(runPaused)
  {
    runPaused = false;
    runStartedAt = millis();
    stageStartedAt = millis();
    applyStageValves();
  }
  else
  {
    runElapsedBeforePause += millis() - runStartedAt;
    stageElapsedBeforePause += millis() - stageStartedAt;
    runPaused = true;
    setValvesOff();
  }

  lastDisplayedSecond = getRunElapsed() / 1000;
  drawRunScreen();
}

void advanceRunStage()
{
  currentStage++;

  if(currentStage >= getStageCount())
  {
    if(mode == 0)
    {
      completedCycles++;
      if(completedCycles >= cycleCount)
      {
        stopRun();
        return;
      }
    }
    else
    {
      stopRun();
      return;
    }

    currentStage = 0;
  }

  stageElapsedBeforePause = 0;
  stageStartedAt = millis();
  applyStageValves();
  drawRunScreen();
}

void updateRun()
{
  if(!runActive || runPaused)
    return;

  unsigned long elapsedSecond = getRunElapsed() / 1000;
  if(elapsedSecond != lastDisplayedSecond)
  {
    drawElapsedTime();
    drawStageStatus();
    lastDisplayedSecond = elapsedSecond;
  }

  unsigned long stageElapsed = getStageElapsed();
  unsigned long stageDuration = (unsigned long)getStageDuration(currentStage) * 1000UL;
  if(stageElapsed >= stageDuration)
    advanceRunStage();
}

// ============================

int getValue(int item)
{
  if(mode == 0)
  {
    switch(item)
    {
      case 1: return cycleEq1;
      case 2: return cycleGasIn;
      case 3: return cycleEq2;
      case 4: return cycleGasOut;
      case 5: return cycleCount;
    }
  }
  else
  {
    switch(item)
    {
      case 1: return gasIn1;
      case 2: return gasIn2;
      case 3: return gasIn3;
      case 4: return gasIn4;
      case 5: return gasIn5;
      case 6: return rampEq1;
      case 7: return rampEq2;
      case 8: return rampGasOut;
    }
  }

  return 0;
}

// ============================

void setValue(int item, int val)
{
  if(val < 0) val = 0;

  if(mode == 0)
  {
    switch(item)
    {
      case 1: cycleEq1    = val; break;
      case 2: cycleGasIn  = val; break;
      case 3: cycleEq2    = val; break;
      case 4: cycleGasOut = val; break;
      case 5: cycleCount  = val; break;
    }
  }
  else
  {
    switch(item)
    {
      case 1: gasIn1     = val; break;
      case 2: gasIn2     = val; break;
      case 3: gasIn3     = val; break;
      case 4: gasIn4     = val; break;
      case 5: gasIn5     = val; break;
      case 6: rampEq1    = val; break;
      case 7: rampEq2    = val; break;
      case 8: rampGasOut = val; break;
    }
  }
}

// ============================

void saveSettings()
{
  Settings s;

  s.mode = mode;

  s.cycleEq1 = cycleEq1;
  s.cycleGasIn = cycleGasIn;
  s.cycleEq2 = cycleEq2;
  s.cycleGasOut = cycleGasOut;
  s.cycleCount = cycleCount;

  s.gasIn1 = gasIn1;
  s.gasIn2 = gasIn2;
  s.gasIn3 = gasIn3;
  s.gasIn4 = gasIn4;
  s.gasIn5 = gasIn5;

  s.rampEq1 = rampEq1;
  s.rampEq2 = rampEq2;
  s.rampGasOut = rampGasOut;

  EEPROM.update(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
  EEPROM.put(EEPROM_DATA_ADDR, s);
}

void loadSettings()
{
  if (EEPROM.read(EEPROM_MAGIC_ADDR) != EEPROM_MAGIC)
  {
    saveSettings();
    return;
  }

  Settings s;

  EEPROM.get(EEPROM_DATA_ADDR, s);

  mode = s.mode;

  cycleEq1 = s.cycleEq1;
  cycleGasIn = s.cycleGasIn;
  cycleEq2 = s.cycleEq2;
  cycleGasOut = s.cycleGasOut;
  cycleCount = s.cycleCount;

  gasIn1 = s.gasIn1;
  gasIn2 = s.gasIn2;
  gasIn3 = s.gasIn3;
  gasIn4 = s.gasIn4;
  gasIn5 = s.gasIn5;

  rampEq1 = s.rampEq1;
  rampEq2 = s.rampEq2;
  rampGasOut = s.rampGasOut;

  if(mode > 1)
    mode = 0;
}

void drawMenu()
{
  lcd.clear();

  int firstLine = 0;

  if(cursorPos > 1)
    firstLine = cursorPos - 1;

  for(int i = 0; i < 4; i++)
  {
    int item = firstLine + i;

    if(item >= getItemCount())
      break;

    lcd.setCursor(0, i);

    if(item == cursorPos)
    {
      if(editMode)
        lcd.print("*");
      else
        lcd.print(">");
    }
    else
    {
      lcd.print(" ");
    }

    const char* label;

    if(mode == 0)
      label = cycleMenu[item];
    else
      label = rampMenu[item];

    lcd.print(label);

    lcd.setCursor(12, i);

    if(item == 0)
    {
      if(mode == 0)
        lcd.print("Cycle");
      else
        lcd.print("Ramp");
    }
    else if(item == getItemCount() - 1)
    {
      lcd.print("Run");
    }
    else
    {
      lcd.print(getValue(item));
    }
  }
}

// ============================

void setup()
{
  pinMode(pinA, INPUT_PULLUP);
  pinMode(pinB, INPUT_PULLUP);
  pinMode(pinSW, INPUT_PULLUP);
  pinMode(gasInValvePin, OUTPUT);
  pinMode(gasOutValvePin, OUTPUT);
  setValvesOff();

  lcd.begin(20, 4);

  loadSettings();

  lastA = digitalRead(pinA);

  drawMenu();
}

// ============================

void loop()
{
  updateRun();

  int currentA = digitalRead(pinA);

  if(!runActive && currentA != lastA)
  {
    if(currentA == LOW)
    {
      bool cw = !digitalRead(pinB);

      if(!editMode)
      {
        if(cw)
        {
          cursorPos++;

          if(cursorPos >= getItemCount())
            cursorPos = 0;
        }
        else
        {
          cursorPos--;

          if(cursorPos < 0)
            cursorPos = getItemCount() - 1;
        }
      }
      else
      {
        if(cursorPos == 0)
        {
          if(cw)
            mode = 1;
          else
            mode = 0;

          cursorPos = 0;
        }
        else
        {
          int v = getValue(cursorPos);

          if(cw)
            v++;
          else
            v--;

          setValue(cursorPos, v);
        }
      }

      drawMenu();
    }
  }

  lastA = currentA;

  // Button

  bool button = digitalRead(pinSW);

  if(button == LOW &&
     lastButton == HIGH &&
     millis() - lastButtonTime > 200)
  {
    buttonPressTime = millis();
    longPressHandled = false;
    buttonStartedRun = false;
    lastButtonTime = millis();

    if(!runActive && cursorPos == getItemCount() - 1 && !editMode)
    {
      startRun();
      buttonStartedRun = true;
    }
    else if(!runActive)
    {
      bool wasEditing = editMode;
      editMode = !editMode;

      if(wasEditing && !editMode)
      {
        saveSettings();

        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Settings Saved");
        delay(500);
      }

      drawMenu();
    }
  }

  if(button == LOW && runActive && !buttonStartedRun && !longPressHandled &&
     millis() - buttonPressTime >= 1000)
  {
    longPressHandled = true;
    stopRun();
  }

  if(button == HIGH && lastButton == LOW && runActive &&
     !longPressHandled && !buttonStartedRun)
  {
    toggleRunPause();
  }

  lastButton = button;
}