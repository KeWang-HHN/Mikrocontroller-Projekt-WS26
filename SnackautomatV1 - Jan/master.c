/*
 * master.c
 *
 * Created: 06.12.2026 19:03:35
 * Author : jan blaschur
 */ 

// Festlegung der Quarzfrequenz
#ifndef F_CPU                   // optional definieren
#define F_CPU 18432000UL        // MiniMEXLE nutzt einen ATmega88 mit 18,432 MHz Quarz
#endif

#include <avr/io.h>				// I/O-Konfiguration (intern weitere Dateien)
#include <stdbool.h>			// Bibliothek fuer Bit-Variable
#include <avr/interrupt.h>      // Definition von Interrupts
#include <util/delay.h>			// Definition von Delays (Wartezeiten)

// Makros
#define SET_BIT(BYTE, BIT)  ((BYTE) |=  (1 << (BIT))) // Bit Zustand in Byte setzen
#define CLR_BIT(BYTE, BIT)  ((BYTE) &= ~(1 << (BIT))) // Bit Zustand in Byte loeschen
#define TGL_BIT(BYTE, BIT)  ((BYTE) ^=  (1 << (BIT))) // Bit Zustand in Byte wechseln (toggle)
#define GET_BIT(BYTE, BIT)  ((BYTE) &   (1 << (BIT))) // Bit Zustand in Byte einlesen

// Konstanten
#define VORTEILER_WERT      90  // Faktor Vorteiler = 90
#define HUNDERTSTEL_WERT    10  // Faktor Hundertstel = 10
#define ZEHNTEL_WERT        10  // Faktor Zehntel = 10

// Münzwerte in Cent
#define COIN_10  10
#define COIN_20  20
#define COIN_50  50
#define COIN_100 100
#define COIN_200 200

// ================================ Globale variablen ===============================================================================
unsigned char vorteiler   = VORTEILER_WERT;   // Zaehlvariable Vorteiler
unsigned char hundertstel = HUNDERTSTEL_WERT; // Zaehlvariable Hundertstel
unsigned char mode       = 0;

uint8_t CashPins[5]   = {PC0, PC1, PC2, PC3, PC4};							// Definition der Pins welche die Müzen erfassen als Array
uint16_t CashValues[5] = {COIN_10, COIN_20, COIN_50, COIN_100, COIN_200};	// Definition der Münzwertigkeit als Array
bool lastButtonState[5] = {false, false, false, false, false};					// false = nicht gedrückt 
uint16_t guthabenCent = 0;													// Guthaben variable bis 65535 cent
// Eventueller Überlaufschutz?

bool timertick;				// Bit-Botschaft alle 0,111ms (Timer-Interrupt)
bool takt100ms;             // Bit-Botschaft alle 100ms
bool takt10ms;				// Bit-Botschaft alle 10ms

// ================================ Pinzuweisungen ===============================================================================
#define ROWS_PORT   PORTB			// Rows der Taster Matrix
#define ROWS_DDR    DDRB
#define ROWS_PIN    PINB

#define COLS_PORT   PORTD			// Cols der Taster Matrix
#define COLS_DDR    DDRD
#define COLS_PIN    PIND

// ================================ Mode-Belegung ===============================================================================
#define MODE_IDLE       0   // Mode 0: Idle / Hauptmenü
#define MODE_AUSWAHL    1   // Mode 1: Produktauswahl und Preisanzeige
#define MODE_GELD       2   // Mode 2: Geldeinwurf (30 s Timer)
#define MODE_RUECKGELD  3   // Mode 3: Rückgeld (Greedy)
#define MODE_AUSGABE    4   // Mode 4: Produktausgabe

// ================================ Algemeine Funktionen ===============================================================================
void init(void);
void initTimer(void);
void initPorts(void);
// ================================ Numpad Funktionen =================================================================================
char NumpadReadInput(void);					// Numpad eingabe lesen
void NumpadSelection(void);					// Numpad Auswahl verarbeiten (Nummer, Position, Preis, evntl.Bestand zu verfügung stellen)
void NumpadBuzzer(void);					// Buzzer betätigung bei knopfdruck
// ================================ Münzerkennung ======================================================================================
void CashReadInput(void);					// Über den Takt wird zb alle 10 ms der Münzen input zwischen gespeichert und weitergegeben
void CashCalcInput(void);					// Berechnen des Geldwertes
void CashCompare(void);						// Preis des Produkt x mit eingeworfenem Geld vergleichen, dabei abwegen ob Cash >= Price -> Produkt ausgeben oder Cash < Price -> Restbetrag anzeigen
void CashCalcChange(void);					// Berechnen des Rückgeldes
//================================ Motor ======================================================================================
void MotorSelection(void);					// Auswahl des anzusprechenden Motors
// ================================ UART-Komunikation ======================================================================================

// ================================ Produkttabelle ======================================================================================
const char ProductNames [5][8] = {"Haribo","Hanuta","Riegel","Cola","RedBull"};
uint16_t ProductPrices [5] = {80,120,150,200,250};
uint16_t ProductPos[5][2] = {{1,1},{1,2},{1,3},{2,1},{2,2}};

int main(void)
{
	init();
	mode = MODE_IDLE;
	while (1)
	{
		if(takt10ms == true){
			takt10ms = false;
			switch(mode){
			
				//================ Hauptmenü ================
				case(MODE_IDLE):
				//UartDisplay0();
				if(NumpadReadInput() != '\0'){
					mode = MODE_AUSWAHL;
				}
				break;
				//================ Produktauswahl/ Preisanzeige ================
				case(MODE_AUSWAHL):
				
				break;
				//================ Geldeinwurf ================
				case(MODE_GELD):
				
				break;
				//================ Rückgledausgabe ================
				case(MODE_RUECKGELD):
				
				break;
				//================ Produktausgabe ================
				case(MODE_AUSGABE):
				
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
			takt100ms = 1;                  //  Botschaft 100ms senden //Bool takt100ms wird auf true gesetzt
		}
	}
}

void init(void){
	initTimer();
	initPorts();
	sei();			// Gennerelle Interupts einschalten
}
void initTimer(){
	    TCCR2A = 0;                     // Timer 2 auf "Normal Mode": Basistakt
	    TCCR2B |= (1<<CS21);          // mit Prescaler /8 betreiben
	    TIMSK2 |= (1<<TOIE2);         // Overflow-Interrupt aktivieren
}
void initPorts(){
	//=============== Numpad Pins ===============
	// Port B0 bis B3 auf Read schalten für Zeile 1 - 4
	ROWS_DDR  |= 0x0F;		// PB0-PB3 als Ausgang
	ROWS_PORT |= 0x0F;		// Alle Zeilen HIGH
	
	// Port D2 bis D4 auf Read schalten für Spalte 1 - 3
	COLS_DDR  &= ~((1<<PD2) | (1<<PD3) | (1<<PD4));	// PD2-PD4 als Eingang
	COLS_PORT |=  (1<<PD2) | (1<<PD3) | (1<<PD4);	// Pull-Ups an
	
	//=============== Münzen Pins ===============
	// PC0..PC4 als Eingang (0)
	DDRC &= ~((1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4));
	// Interne Pull-Ups aktivieren (1) -> Ruhezustand ist HIGH
	PORTC |= (1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4);
	
	//=============== LCD-Pins ===============
	//
	
	//=============== UART-Pins ===============
	//
}
char NumpadReadInput(void){
	char pressedKey = '\0';			// Standard Tastendruck rückgabe und abgleich = 0
	
	for (uint8_t row = 0; row < 4; row++){		// Jeden Zyklus wird eine Zeile aktiv angesteuert und prüft ob dort eine Taste gedrückt wurde
		ROWS_PORT |= 0x0F;			// Alle Zeilen wieder HIGH
		ROWS_PORT &= ~(1 << row);	// Aktuelle Zeile auf LOW
		_delay_us(10);				// Kurze Wartezeit für Pegelwechsel
		
		for (uint8_t col = 0; col < 3; col++){	// Jeden Zyklus wird eine Spalte abgefragt
			
			if (!(COLS_PIN & (1<<(col+2)))){	// Der Taster der Im Zyklus angesprochen wird auf einen Low zustand abgefragt
				// Taste wurde gedrückt -> Wechsle Zeilen/Spalten in ein Zeichen um:
				char keyMap[4][3] = {
					{'1', '2', '3'},
					{'4', '5', '6'},
					{'7', '8', '9'},
					{'*', '0', '#'}
				};
				pressedKey = keyMap[row][col];	// pressedKey wird das entsprechende zeichen zugewiesen
				
				return pressedKey;				// Das Zeichen wird zurückgegeben
			}
		}
	}
	return '\0';	// Wenn keine Taste betätigt wurde wird \0 als Zeichen ausgegeben
}
void CashReadInput(void){
	for (uint8_t i = 0; i < 5; i++) {
		// Aktuellen Zustand lesen: false (0) = gedrückt (nach GND gezogen), true (!=0) = losgelassen
		bool currentPressed = ((PINC & (1 << CashPins[i])) == 0);

		// Fallende Flanke erkennen: vorher nicht gedrückt, jetzt gedrückt
		if (currentPressed && !lastButtonState[i]) {
			guthabenCent += CashValues[i];
		}

		lastButtonState[i] = currentPressed;
	}
}
void CashCalcInput(void){
	
}
void CashCompare(void){
	
}
void CashCalcChange(void){
	
}

void MotorSelection(void){
	
}