/*
 * SnackautomatV1.c
 *
 * Created: 08.11.2026 14:59:35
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
#include <stdio.h>					// Benötigt für sprintf in DisplayShowProductPrice();
									// Evntl. ander lösung suchen wegen hohem leistungsverbrauch
#include "lcd_lib_de.h"

// Makros
#define SET_BIT(BYTE, BIT)  ((BYTE) |=  (1 << (BIT))) // Bit Zustand in Byte setzen
#define CLR_BIT(BYTE, BIT)  ((BYTE) &= ~(1 << (BIT))) // Bit Zustand in Byte loeschen
#define TGL_BIT(BYTE, BIT)  ((BYTE) ^=  (1 << (BIT))) // Bit Zustand in Byte wechseln (toggle)
#define GET_BIT(BYTE, BIT)  ((BYTE) &   (1 << (BIT))) // Bit Zustand in Byte einlesen

// Konstanten
#define VORTEILER_WERT      90  // Faktor Vorteiler = 60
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
unsigned char modus       = 0;

uint8_t CashPins[5]   = {PC0, PC1, PC2, PC3, PC4};							// Definition der Pins welche die Müzen erfassen als Array
uint16_t CashValues[5] = {COIN_10, COIN_20, COIN_50, COIN_100, COIN_200};	// Definition der Münzwertigkeit als Array
bool lastButtonState[5] = {true, true, true, true, true};					// true = nicht gedrückt (Pull-Up HIGH) als Array	
uint16_t guthabenCent = 0;													// Guthaben variable bis 65535 cent		  
	// Eventueller Überlaufschutz?
	
bool timertick;              // Bit-Botschaft alle 0,111ms (Timer-Interrupt)
bool takt100ms;              // Bit-Botschaft alle 100ms

#define ROWS_PORT   PORTB			// Rows der Taster Matrix
#define ROWS_DDR    DDRB
#define ROWS_PIN    PINB

#define COLS_PORT   PORTD			// Cols der Taster Matrix
#define COLS_DDR    DDRD
#define COLS_PIN    PIND

// ================================ Algemeine Funktionen ===============================================================================
void init(void);
void initPorts(void);
// ================================ Display Funktionen =================================================================================
void initDisplay(void);						// Initialisierung Display und Startanzeige
void DisplayIdle(void);						// Idle Animation des Display im Wartemodus 
void DisplayShowProductPrice(uint16_t ProductPrice);			// Anzeige des Produkt Preises
void DisplayShowCash(uint16_t RemaningAmount);					// Anzeige des Eingeworfenen Geldes
void DisplayAnimationProductOutput(void);	// Animation bei Ausge des Produkt x 

void DisplayShowInsertCash(void);			// Anzeige der Aufforderung den Geldbetrag für Produkt x einzuwerfen
void DisplayShowChange(void);				// Anzeige des Wechselgeldes
void DisplayCancel(void);					// Anzeige das der Vorgang abgebrochen wurde
void DisplayClear(void);					// Display anzeige zurücksetzen
// ================================ Numpad Funktionen =================================================================================
char NumpadReadInput(void);					// Numpad eingabe lesen
void NumpadSelection(void);					// Numpad Auswahl verarbeiten (Nummer, Position, Preis, evntl.Bestand zu verfügung stellen)
void NumpadBuzzer(void);					// Buzzer betätigung bei knopfdruck
//================================ Münzerkennung ======================================================================================
void CashPinInit(void);
void CashReadInput(void);					// Über den Takt wird zb alle 10 ms der Münzen input zwischen gespeichert und weitergegeben
void CashCalcInput(void);					// Berechnen des Geldwertes
void CashCompare(void);						// Preis des Produkt x mit eingeworfenem Geld vergleichen, dabei abwegen ob Cash >= Price -> Produkt ausgeben oder Cash < Price -> Restbetrag anzeigen
void CashCalcChange(void);					// Berechnen des Rückgeldes 
//================================ Münzerkennung ======================================================================================
void MotorSelection(void);					// Auswahl des anzusprechenden Motors


int main(void)
{
	init();
	
    while (1) 
    {
		switch(mode){
			default:
			
			//================ Hauptmenü ================
			case(0):	
			DisplayIdle();	
			NumpadReadInput();	
			mode = 0;			
			break;
			//================ Produktauswahl/ Preisanzeige ================
			case(1):
			mode = 0;				
			break;
			//================ Geldeinwurf ================
			case(2):
			mode = 0;				
			break;
			//================ Rückgeldausgabe ================
			case(3):
			mode = 0;				
			break;
			//================ Produktausgabe ================
			case(4):
			mode = 0;
			break;
			
			
		}
		
    }
}

// Interrupt-Routine ==========================================================
ISR(TIMER2_OVF_vect){
	timertick = 1;                  // Botschaft 0,166ms senden
	--vorteiler;                    // Vorteiler dekrementieren
	if (vorteiler==0)               // wenn 0 erreicht: 10ms abgelaufen
	{
		vorteiler = VORTEILER_WERT; //  Vorteiler auf Startwert
		takt10ms = 1;               //  Botschaft 10ms senden
		NumpadReadInput();
		--hundertstel;              //  Hunderstelzaehler dekrementieren
		
		if (hundertstel==0)             // wenn 0 erreicht: 100ms abgelaufen
		{
			hundertstel = HUNDERTSTEL_WERT; // Teiler auf Startwert
			takt100ms = 1;                  //  Botschaft 100ms senden //Bool takt100ms wird auf true gesetzt
			
		}
	}
}

void init(void){
	initPorts();
	initDisplay();
	
}

void initPorts(){
	//=============== Numpad Pins ===============
	// Port B0 bis B3 auf Read schalten für Zeile 1 - 4
	
	// Port D2 bis D4 auf Read schalten für Spalte 1 - 3
	
	//=============== Münzen Pins ===============
	// Port C0 bis C4 auf Read Schalten und Pullups anschalten
	void CashPinInit(void);
	
	//=============== LCD-Pins ===============
	//
	
	//=============== UART-Pins ===============
	//
}

void initDisplay(){
	lcd_init();							// Initialisierungsroutine aus der lcd_lib
	
	lcd_gotoxy(0,0);					// Cursor auf 1. Zeile, 1. Zeichen
	lcd_putstr(" Booting... ");		// Ausgabe Festtext: 16 Zeichen
	
	lcd_gotoxy(1,0);					// Cursor auf 2. Zeile, 1. Zeichen
	lcd_putstr(" ...  ");		// Ausgabe Festtext: 16 Zeichen
}

void DisplayIdle(){
	lcd_gotoxy(0,0);					// Cursor auf 1. Zeile, 1. Zeichen
	lcd_putstr("=====Produkt====");		// Ausgabe Festtext: 16 Zeichen
	
	lcd_gotoxy(1,0);					// Cursor auf 2. Zeile, 1. Zeichen
	lcd_putstr("=====Auswahl====");		// Ausgabe Festtext: 16 Zeichen
}

void DisplayShowProductPrice(uint16_t ProductPrice){
	uint16_t euro = ProductPrice / 100;					// Preis des Produkts aus Cent in Euro umrechnen
	uint16_t cents = ProductPrice % 100;				// Preis des Produkts aus Cent in Cent berechnen
	char buffer[16];									// Definieren eines Char arrays mit 16 stellen
	sprintf(buffer, "Preis: %d,%.2f", euro,cents);	// %d -> Betrag in Euro %02d -> Betrag in Cent in format 5cent -> 05
	
	lcd_clearDisplay();
	lcd_gotoxy(0,0);					// Cursor auf 1. Zeile, 1. Zeichen
	lcd_putstr(buffer);					// Ausgabe Festtext: 16 Zeichen
}

void DisplayAnimationProductOutput(void){
	
}

void DisplayShowInsertCash(void){
	
}

void DisplayShowChange(void){
	
}

void DisplayCancel(void){
	
}

void DisplayClear(void){
	
}

void DisplayShowCash(uint16_t RemaningAmount){
	uint16_t euro = RemaningAmount / 100;
	uint16_t cents = RemaningAmount % 100;
	
	char buffer[16];									// Definieren eines Char arrays mit 16 stellen
	
	sprintf(buffer, "Restbetrag: %d,02f", euro,cents);	// %d -> Betrag in Euro %02d -> Betrag in Cent in format 5cent -> 05
	lcd_clearline(1);
	lcd_gotoxy(1,0);					// Cursor auf 2. Zeile, 1. Zeichen
	lcd_putstr(buffer);					// Ausgabe Festtext: 16 Zeichen
}

char NumpadReadInput(void){
	char pressedKey = '\0';			// Standard Tastendruck rückgabe und abgleich = 0
	for (uint8_t row = 0; row < 4; row++){		// Jeden Zyklus wird eine Zeile aktiv angesteuert und prüft ob dort eine Taste gedrückt wurde
		// Port initialisierung
		ROWS_DDR  = 0b00001111;		// PB0-PB3 als Ausgang
		ROWS_PORT = 0b00001111;		// Alle Zeilen HIGH
		COLS_DDR  = 0b11100011;		// PD2-PD4 als Eingang (Bits 2,3,4 auf 0)
		COLS_PORT = 0b00011100;		// Interne Pull-Ups für PD2-PD4 aktivieren
		
		ROWS_PORT &= ~(1 << row);	// Aktuelle Zeile auf LOW bzw GND Ziehen
		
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
	//WAS IST \0???????
}

void CashPinInit(void){
	// PC0..PC4 als Eingang (0)
	DDRC &= ~((1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4));
	// Interne Pull-Ups aktivieren (1) -> Ruhezustand ist HIGH
	PORTC |= (1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4);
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