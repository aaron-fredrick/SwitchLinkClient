
#include <Arduino.h>

static const uint8_t LED_PIN = 13;

void setup()
{
	Serial.begin(115200);

	pinMode(LED_PIN, OUTPUT);

	Serial.println();
	Serial.println("GPIO13 LED pre-test started");
}

void loop()
{
	digitalWrite(LED_PIN, HIGH);
	Serial.println("GPIO13: HIGH");
	delay(500);

	digitalWrite(LED_PIN, LOW);
	Serial.println("GPIO13: LOW");
	delay(500);
}
