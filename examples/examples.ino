#include <TX07K-TXC.h>

#define RX_DATA_PIN    2
#define RX_ENABLE_PIN  3
#define TX_DATA_PIN    6

#define FRAME_BITS        42
#define FRAME_BYTES       6
#define FRAME_HEX_LENGTH  12

#define TX_PULSE_US  580
#define TX_BIT0_US   2040
#define TX_BIT1_US   4070
#define TX_SYNC_US   9000
#define TX_REPEATS   6
#define TX_PERIOD_MS   49806UL
#define TX_STALE_MS    1800000UL

void OutsideTemperatureChanged(double temperature, uint8_t channel, uint8_t sensorId, uint8_t* rawData, bool transmitedByButton);

TX07KTXC outsideTemperatureSensor(RX_DATA_PIN, RX_ENABLE_PIN, OutsideTemperatureChanged);

char line[FRAME_HEX_LENGTH];
uint8_t lineLength = 0;
bool lineOverflow = false;

uint8_t txFrame[FRAME_BYTES];
bool txScheduled = false;
unsigned long txSlotMillis = 0;
unsigned long txFrameMillis = 0;

void OutsideTemperatureChanged(double temperature, uint8_t channel, uint8_t sensorId, uint8_t* rawData, bool transmitedByButton)
{
  Serial.write(rawData, 5);
  Serial.write("\r\n");
}

int8_t HexValue(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

bool ParseFrame(const char *hex, uint8_t *frame)
{
  for (uint8_t i = 0; i < FRAME_BYTES; i++)
  {
    int8_t high = HexValue(hex[i * 2]);
    int8_t low = HexValue(hex[i * 2 + 1]);
    if (high < 0 || low < 0)
    {
      return false;
    }
    frame[i] = (high << 4) | low;
  }
  if ((frame[5] & 0x3F) != 0)
  {
    return false;
  }
  uint8_t sum = 0;
  for (uint8_t n = 0; n < 9; n++)
  {
    sum += (n % 2 == 0) ? (frame[n / 2] >> 4) : (frame[n / 2] & 0x0F);
  }
  uint8_t checksum = ((frame[4] & 0x0F) << 2) | (frame[5] >> 6);
  return (sum & 0x3F) == checksum;
}

void SendPulse(unsigned int gap)
{
  digitalWrite(TX_DATA_PIN, HIGH);
  delayMicroseconds(TX_PULSE_US);
  digitalWrite(TX_DATA_PIN, LOW);
  delayMicroseconds(gap);
}

void SendSeparator()
{
  SendPulse(TX_SYNC_US);
  SendPulse(TX_BIT0_US);
  SendPulse(TX_SYNC_US);
}

void SendFrame(const uint8_t *frame)
{
  outsideTemperatureSensor.Pause();
  SendSeparator();
  for (uint8_t repeat = 0; repeat < TX_REPEATS; repeat++)
  {
    for (uint8_t bit = 0; bit < FRAME_BITS; bit++)
    {
      bool one = (frame[bit / 8] & (0x80 >> (bit % 8))) != 0;
      SendPulse(one ? TX_BIT1_US : TX_BIT0_US);
    }
    SendSeparator();
  }
  outsideTemperatureSensor.Resume();
}

void ReadSerial()
{
  while (Serial.available() > 0)
  {
    char c = Serial.read();
    if (c == '\r')
    {
      continue;
    }
    if (c != '\n')
    {
      if (lineLength < FRAME_HEX_LENGTH)
      {
        line[lineLength++] = c;
      }
      else
      {
        lineOverflow = true;
      }
      continue;
    }
    uint8_t frame[FRAME_BYTES];
    if (!lineOverflow && lineLength == FRAME_HEX_LENGTH && ParseFrame(line, frame))
    {
      memcpy(txFrame, frame, FRAME_BYTES);
      txFrameMillis = millis();
      if (!txScheduled)
      {
        txScheduled = true;
        txSlotMillis = txFrameMillis;
        SendFrame(txFrame);
      }
    }
    lineLength = 0;
    lineOverflow = false;
  }
}

void TransmitOnSchedule()
{
  if (!txScheduled || millis() - txSlotMillis < TX_PERIOD_MS)
  {
    return;
  }
  txSlotMillis += TX_PERIOD_MS;
  if (millis() - txFrameMillis <= TX_STALE_MS)
  {
    SendFrame(txFrame);
  }
}

void setup()
{
  Serial.begin(9600);
  pinMode(TX_DATA_PIN, OUTPUT);
  digitalWrite(TX_DATA_PIN, LOW);
  outsideTemperatureSensor.Init();
}

void loop()
{
  outsideTemperatureSensor.CheckTemperature();
  ReadSerial();
  TransmitOnSchedule();
}
