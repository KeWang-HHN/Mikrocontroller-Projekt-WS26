/*
 * master.c  (Snackautomat V4 - Master)
 *
 * Created: 13.12.2026 14:01:35
 * Author : jan blaschur
 *
 * Aufgabe des Masters:
 *   - Tastenfeld (4x3) und Muenztaster einlesen
 *   - Zustandsautomat (Mode 0..4) laut PAP abarbeiten
 *   - jede Aenderung als kurze Text-Nachricht per SPI an den Slave schicken,
 *     der Slave zeigt sie auf den beiden LCDs an
 *
 * SPI-Protokoll (Text, mit '\0' abgeschlossen, max. 15 Zeichen):
 *   "I"         Idle / Hauptmenue anzeigen
 *   "P<nr>"     Produkt <nr> (1..5) gewaehlt -> Name + Preis anzeigen
 *   "E<nr>"     Produkt <nr> ist ausverkauft
 *   "G<cent>"   Geldeinwurf laeuft, bisher <cent> eingeworfen
 *   "R<cent>"   genug Geld, Rueckgeld <cent>
 *   "A<nr>"     Produkt <nr> wird ausgegeben
 *   "X"         Abbruch (Taste * oder 30 s abgelaufen)
 */

// Festlegung der Quarzfrequenz
#ifndef F_CPU                   // optional definieren
#define F_CPU 18432000UL        // MiniMEXLE nutzt einen ATmega88 mit 18,432 MHz Quarz
#endif

#include <avr/io.h>				// I/O-Konfiguration (intern weitere Dateien)
#include <stdbool.h>			// Bibliothek fuer Bit-Variable
#include <stdio.h>				// snprintf fuer die SPI-Nachrichten
#include <avr/interrupt.h>      // Definition von Interrupts
#include <util/delay.h>			// Definition von Delays (Wartezeiten)

// Makros
#define SET_BIT(BYTE, BIT)  ((BYTE) |=  (1 << (BIT))) // Bit Zustand in Byte setzen
#define CLR_BIT(BYTE, BIT)  ((BYTE) &= ~(1 << (BIT))) // Bit Zustand in Byte loeschen
#define TGL_BIT(BYTE, BIT)  ((BYTE) ^=  (1 << (BIT))) // Bit Zustand in Byte wechseln (toggle)
#define GET_BIT(BYTE, BIT)  ((BYTE) &   (1 << (BIT))) // Bit Zustand in Byte einlesen

// Konstanten
#define VORTEILER_WERT      90		// Faktor Vorteiler = 90
#define HUNDERTSTEL_WERT    10		// Faktor Hundertstel = 10
#define ZEHNTEL_WERT        10		// Faktor Zehntel = 10
#define GELD_ZEIT           3000	// 3000 x 10ms = 30s Zeit fuer Geldeinwurf
#define ANZEIGE_ZEIT        200		// 200 x 10ms = 2s Meldung stehen lassen

// Muenzwerte in Cent
#define COIN_10  10
#define COIN_20  20
#define COIN_50  50
#define COIN_100 100
#define COIN_200 200

// ================================ Globale variablen ===============================================================================
unsigned char vorteiler   = VORTEILER_WERT;   // Zaehlvariable Vorteiler (nur in der ISR benutzt)
unsigned char hundertstel = HUNDERTSTEL_WERT; // Zaehlvariable Hundertstel (nur in der ISR benutzt)
unsigned char mode        = 0;

uint8_t CashPins[5]   = {PC0, PC1, PC2, PC3, PC4};							// Definition der Pins welche die Muenzen erfassen als Array
uint16_t CashValues[5] = {COIN_10, COIN_20, COIN_50, COIN_100, COIN_200};	// Definition der Muenzwertigkeit als Array
bool lastButtonState[5] = {false, false, false, false, false};				// false = nicht gedrueckt
uint16_t guthabenCent = 0;													// Guthaben variable bis 65535 cent

// "volatile": diese Bits werden in der ISR gesetzt und in main() gelesen.
// Ohne volatile darf der Compiler (-Os) den Wert in einem Register halten -> main() sieht den Takt nie.
volatile bool timertick;	// Bit-Botschaft alle 0,111ms (Timer-Interrupt)
volatile bool takt100ms;	// Bit-Botschaft alle 100ms
volatile bool takt10ms;		// Bit-Botschaft alle 10ms

char button_old = '\0';		// Taste im letzten 10ms-Zyklus
char button_new = '\0';		// nur bei NEUEM Tastendruck != '\0'
uint16_t geldTimer = 0;		// Restzeit Geldeinwurf in 10ms-Schritten
uint16_t wartezeit = 0;		// Anzeigezeit einer Meldung in 10ms-Schritten
uint8_t product = 0;		// gewaehltes Produkt 1..5 (0 = keins)

// ================================ Pinzuweisungen ===============================================================================
#define ROWS_PORT   PORTD			// Zeilen der Tastermatrix (PD4-PD7)
#define ROWS_DDR    DDRD
#define ROWS_PIN    PIND

#define COLS_PORT   PORTD			// Spalten der Tastermatrix (PD1-PD3)
#define COLS_DDR    DDRD
#define COLS_PIN    PIND

#define DDR_SPI DDRB				// SPI Kommunikation
#define DD_MOSI PB3					// SPI Kommunikation
#define DD_MISO PB4					// SPI Kommunikation
#define DD_SCK  PB5					// SPI Kommunikation
#define SS_PIN  PB2					// SPI Kommunikation

// ================================ Mode-Belegung ===============================================================================
#define MODE_IDLE       0   // Mode 0: Idle / Hauptmenue
#define MODE_AUSWAHL    1   // Mode 1: Produktauswahl und Preisanzeige
#define MODE_GELD       2   // Mode 2: Geldeinwurf (30 s Timer)
#define MODE_RUECKGELD  3   // Mode 3: Rueckgeld (Greedy, folgt spaeter)
#define MODE_AUSGABE    4   // Mode 4: Produktausgabe

// ================================ Algemeine Funktionen ===============================================================================
void init(void);
void initTimer(void);
void initPorts(void);
// ================================ Numpad Funktionen =================================================================================
char NumpadReadInput(void);					// Numpad eingabe lesen
void NumpadSelection(void);					// Bestand des gewaehlten Produkts verringern
void ProduktWaehlen(char taste);			// Ziffer 1..5 als Produkt uebernehmen und an Slave melden
void NumpadBuzzer(void);					// Buzzer betaetigung bei knopfdruck (spaeter)
// ================================ Muenzerkennung ======================================================================================
bool CashReadInput(void);					// Muenztaster mit Flankenerkennung lesen, true = neue Muenze
void CashCalcInput(void);					// Berechnen des Geldwertes
void CashCompare(void);						// Preis mit eingeworfenem Geld vergleichen
void CashCalcChange(void);					// Berechnen des Rueckgeldes
//================================ Motor ======================================================================================
void MotorSelection(void);					// Auswahl des anzusprechenden Motors
// ================================ SPI-Komunikation ======================================================================================
void SPI_MasterInit(void);					// Initialisierung der Master-Seite
uint8_t SPI_masterTransmit(uint8_t cData);	// ein Byte senden (und empfangen)
void SPI_sendString(char* str);				// String inkl. '\0' senden
void SPI_sendCommand(char cmd, uint16_t wert);	// Nachricht "<cmd><wert>" bauen und senden
// ================================ Produkttabelle ======================================================================================
const char ProductNames [5][8] = {"Haribo","Hanuta","Riegel","Cola","RedBull"};
uint8_t ProductNumber[5] = {1,2,3,4,5};
uint16_t ProductPrices [5] = {80,120,150,200,250};		// muss zur Tabelle im Slave passen!
uint16_t ProductPos[5][2] = {{1,1},{1,2},{1,3},{2,1},{2,2}};
uint8_t ProductStock[5] = {3,2,5,2,7};

int main(void)
{
	init();

	_delay_ms(500);					// Slave Zeit geben, seine Displays zu initialisieren
	mode = MODE_IDLE;
	SPI_sendCommand('I', 0);		// erste SPI-Nachricht: Hauptmenue anzeigen

	while (1)
	{
		if (takt10ms == true){
			takt10ms = false;
			char button = NumpadReadInput();	// aktuelle Taste lesen
			button_new = '\0';

			if (button != button_old){			// Flanke: Taste hat sich geaendert
				button_new = button;
			}
			button_old = button;


			switch (mode){

				//================ Hauptmenue ================
				case(MODE_IDLE):
					if (wartezeit > 0){						// noch eine Meldung (z.B. Abbruch) sichtbar
						wartezeit--;
						if (wartezeit == 0){
							SPI_sendCommand('I', 0);		// danach wieder Hauptmenue
						}
					}
					else if (button_new != '\0'){
						product = 0;
						mode = MODE_AUSWAHL;
						ProduktWaehlen(button_new);		// war es schon eine Ziffer, gleich verarbeiten
					}
				break;


				//================ Produktauswahl/ Preisanzeige ================
				case(MODE_AUSWAHL):
					if (button_new >= '1' && button_new <= '5'){	// Ziffer = Produktnummer
						ProduktWaehlen(button_new);
					}
					else if (button_new == '#' && product != 0){	// bestaetigen
						guthabenCent = 0;
						geldTimer = GELD_ZEIT;						// 30s-Countdown starten
						SPI_sendCommand('G', guthabenCent);			// "Bitte Geld einwerfen"
						mode = MODE_GELD;
					}
					else if (button_new == '*'){					// abbrechen
						product = 0;
						SPI_sendCommand('I', 0);
						mode = MODE_IDLE;
					}
				break;

				//================ Geldeinwurf ================
				case(MODE_GELD):
					// Vergleich zuerst: so liegt zwischen "G" und "R" immer mindestens ein 10ms-Takt
					if (guthabenCent >= ProductPrices[product - 1]){	// genug Geld eingeworfen
						SPI_sendCommand('R', guthabenCent - ProductPrices[product - 1]);
						wartezeit = ANZEIGE_ZEIT;
						mode = MODE_RUECKGELD;
					}
					else if (button_new == '*' || geldTimer == 0){		// Abbruch oder 30s abgelaufen
						// eingeworfenes Geld zurueckgeben (spaeter)
						SPI_sendCommand('X', 0);
						product = 0;
						wartezeit = ANZEIGE_ZEIT;
						mode = MODE_IDLE;
					}
					else {
						geldTimer--;									// 10ms weniger Restzeit
						if (CashReadInput()){							// neue Muenze erkannt
							SPI_sendCommand('G', guthabenCent);			// neuen Stand an Slave
						}
					}
				break;

				//================ Rueckgeldausgabe ================
				case(MODE_RUECKGELD):
					// Rueckgeld-Berechnung (Greedy) folgt; hier nur Anzeige fuer 2s
					if (wartezeit > 0){
						wartezeit--;
					}
					else {
						NumpadSelection();							// Bestand verringern
						SPI_sendCommand('A', product);				// Ausgabe anzeigen
						wartezeit = ANZEIGE_ZEIT;
						mode = MODE_AUSGABE;
					}
				break;

				//================ Produktausgabe ================
				case(MODE_AUSGABE):
					// Motoransteuerung folgt; hier nur Anzeige fuer 2s
					if (wartezeit > 0){
						wartezeit--;
					}
					else {
						product = 0;
						guthabenCent = 0;
						SPI_sendCommand('I', 0);
						mode = MODE_IDLE;
					}
				break;

				//================ default ================
				default: mode = MODE_IDLE;	break;

			}
		}
	}
}

// Interrupt-Routine ==========================================================
ISR(TIMER2_OVF_vect){
	timertick = 1;                  // Botschaft 0,111ms senden
	--vorteiler;                    // Vorteiler dekrementieren
	if (vorteiler==0)               // wenn 0 erreicht: 10ms abgelaufen
	{
		vorteiler = VORTEILER_WERT; //  Vorteiler auf Startwert
		takt10ms = 1;               //  Botschaft 10ms senden

		--hundertstel;              //  Hunderstelzaehler dekrementieren

		if (hundertstel==0)             // wenn 0 erreicht: 100ms abgelaufen
		{
			hundertstel = HUNDERTSTEL_WERT; // Teiler auf Startwert
			takt100ms = 1;                  //  Botschaft 100ms senden
		}
	}
}

void init(void){
	initTimer();
	initPorts();
	SPI_MasterInit();
	sei();			// Generelle Interrupts einschalten
}
void initTimer(void){
	TCCR2A = 0;                     // Timer 2 auf "Normal Mode": Basistakt
	TCCR2B |= (1<<CS21);            // mit Prescaler /8 betreiben -> 18,432MHz/8/256 = 9kHz
	TIMSK2 |= (1<<TOIE2);           // Overflow-Interrupt aktivieren
}
void initPorts(void){
	//=============== Numpad Pins ===============
	// Zeilen PD4 bis PD7 als Ausgang, alle HIGH
	ROWS_DDR  |= 0xF0;
	ROWS_PORT |= 0xF0;

	// Spalten PD1 bis PD3 als Eingang mit Pull-Ups
	COLS_DDR  &= ~((1<<PD1) | (1<<PD2) | (1<<PD3));
	COLS_PORT |=  (1<<PD1) | (1<<PD2) | (1<<PD3);

	//=============== Muenzen Pins ===============
	// PC0..PC4 als Eingang (0)
	DDRC &= ~((1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4));
	// Interne Pull-Ups aktivieren (1) -> Ruhezustand ist HIGH
	PORTC |= (1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4);

	//=============== SPI-Pins ===============
	// werden in SPI_MasterInit() gesetzt
}
char NumpadReadInput(void){
	// Tastenbelegung (Zeile, Spalte) -> Zeichen
	static const char keyMap[4][3] = {
		{'1', '2', '3'},
		{'4', '5', '6'},
		{'7', '8', '9'},
		{'*', '0', '#'}
	};

	for (uint8_t row = 0; row < 4; row++){		// Jeden Zyklus wird eine Zeile aktiv angesteuert und geprueft ob dort eine Taste gedrueckt wurde
		ROWS_PORT |= 0xF0;				// Alle Zeilen (PD4-PD7) HIGH
		ROWS_PORT &= ~(1 << (row+4));	// Aktuelle Zeile auf LOW
		_delay_us(10);					// Kurze Wartezeit fuer Pegelwechsel

		for (uint8_t col = 0; col < 3; col++){	// Jeden Zyklus wird eine Spalte abgefragt
			if (!(COLS_PIN & (1<<(col+1)))){	// Der Taster der im Zyklus angesprochen wird auf einen Low zustand abgefragt
				ROWS_PORT |= 0xF0;				// Zeilen wieder in Ruhe (HIGH)
				return keyMap[row][col];		// Das Zeichen wird zurueckgegeben
			}
		}
	}
	ROWS_PORT |= 0xF0;
	return '\0';	// Wenn keine Taste betaetigt wurde wird \0 als Zeichen ausgegeben
}

void NumpadSelection(void){
	if (product != 0 && ProductStock[product - 1] > 0){
		ProductStock[product - 1]--;		// Index 0..4, Produktnummer 1..5
	}
}

void ProduktWaehlen(char taste){
	if (taste < '1' || taste > '5'){
		return;								// keine gueltige Produktnummer
	}
	product = taste - '0';					// '3' -> 3
	if (ProductStock[product - 1] == 0){
		SPI_sendCommand('E', product);		// ausverkauft
		product = 0;
	}
	else {
		SPI_sendCommand('P', product);		// Name + Preis anzeigen
	}
}

bool CashReadInput(void){
	bool neueMuenze = false;
	for (uint8_t i = 0; i < 5; i++) {
		// Aktueller Zustand: Pin LOW = gedrueckt (nach GND gezogen)
		bool currentPressed = ((PINC & (1 << CashPins[i])) == 0);

		// Flanke erkennen: vorher nicht gedrueckt, jetzt gedrueckt
		if (currentPressed && !lastButtonState[i]) {
			guthabenCent += CashValues[i];
			neueMuenze = true;
		}

		lastButtonState[i] = currentPressed;
	}
	return neueMuenze;
}
void CashCalcInput(void){

}
void CashCompare(void){

}
void CashCalcChange(void){

}

void MotorSelection(void){

}

void SPI_MasterInit(void){
	DDR_SPI |= (1<<DD_MOSI) | (1<<DD_SCK) | (1<<SS_PIN);	// MOSI, SCK, SS als Ausgang
	DDR_SPI &= ~(1<<DD_MISO);								// MISO als Eingang
	PORTB   |= (1<<SS_PIN);									// SS HIGH = Slave nicht ausgewaehlt

	SPCR = (1<<SPE) | (1<<MSTR) | (1<<SPR1) | (1<<SPR0);	// SPI an, Master, F_CPU/128 = 144 kHz
}

uint8_t SPI_masterTransmit(uint8_t cData){
	SPDR = cData;
	while(!(SPSR & (1<<SPIF)));		// Warten bis die Uebertragung fertig ist
	return SPDR;
}

void SPI_sendString(char *str){
	PORTB &= ~(1<<SS_PIN);		// Slave auswaehlen (SS LOW)
	_delay_us(10);

	while(*str != '\0'){
		SPI_masterTransmit((uint8_t)*str);
		str++;
		_delay_us(20);			// Slave-ISR Zeit geben, das Byte abzuholen
	}
	SPI_masterTransmit('\0');	// String-Ende markieren

	_delay_us(10);
	PORTB |= (1<<SS_PIN);		// Slave abwaehlen (SS HIGH)
}

void SPI_sendCommand(char cmd, uint16_t wert){
	char msg[8];							// z.B. "G1234" + '\0'
	snprintf(msg, sizeof(msg), "%c%u", cmd, wert);
	SPI_sendString(msg);
}
