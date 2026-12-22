/*
 * masterV5.c
 *
 * Created: 16.12.2026 11:55:41
 *  Author: Jan Blaschur
 */ 

// Festlegung der Quarzfrequenz
#ifndef F_CPU                   // optional definieren
#define F_CPU 18432000UL        // MiniMEXLE nutzt einen ATmega88 mit 18,432 MHz Quarz
#endif

#include <avr/io.h>				// I/O-Konfiguration (intern weitere Dateien)
#include <stdbool.h>			// Bibliothek fuer Bit-Variable
#include <avr/interrupt.h>      // Definition von Interrupts
#include <util/delay.h>			// Definition von Delays (Wartezeiten)
#include <stdio.h>

// Makros
#define SET_BIT(BYTE, BIT)  ((BYTE) |=  (1 << (BIT))) // Bit Zustand in Byte setzen
#define CLR_BIT(BYTE, BIT)  ((BYTE) &= ~(1 << (BIT))) // Bit Zustand in Byte loeschen
#define TGL_BIT(BYTE, BIT)  ((BYTE) ^=  (1 << (BIT))) // Bit Zustand in Byte wechseln (toggle)
#define GET_BIT(BYTE, BIT)  ((BYTE) &   (1 << (BIT))) // Bit Zustand in Byte einlesen

// Konstanten
#define VORTEILER_WERT      90  // Faktor Vorteiler = 90
#define HUNDERTSTEL_WERT    10  // Faktor Hundertstel = 10
#define ZEHNTEL_WERT        10  // Faktor Zehntel = 10
#define GELD_ZEIT           3000	// 3000 x 10ms = 30s Zeit fuer Geldeinwurf

// Münzwerte in Cent
#define COIN_10  10
#define COIN_20  20
#define COIN_50  50
#define COIN_100 100
#define COIN_200 200

#define PRODUCT_AMOUNT 5				// Anzahl der Produkte
#define ANZEIGE_ZEIT 300				// 200 x 10ms = 2s

// ================================ Globale variablen ===============================================================================
unsigned char vorteiler   = VORTEILER_WERT;   // Zaehlvariable Vorteiler
unsigned char hundertstel = HUNDERTSTEL_WERT; // Zaehlvariable Hundertstel
unsigned char mode       = 0;
bool idleCheck = false;						// Abfrage ob sich der Ablauf und Display in diesem Modus befinden
bool auswahlCheck = false;					// Abfrage ob sich der Ablauf und Display in diesem Modus befinden
bool geldCheck = false;						// Abfrage ob sich der Ablauf und Display in diesem Modus befinden
bool rueckgelCheck = false;					// Abfrage ob sich der Ablauf und Display in diesem Modus befinden
bool ausgabeCheck = false;					// Abfrage ob sich der Ablauf und Display in diesem Modus befinden

uint8_t CashPins[PRODUCT_AMOUNT]   = {PC0, PC1, PC2, PC3, PC4};							// Definition der Pins welche die Müzen erfassen als Array
uint16_t CashValues[PRODUCT_AMOUNT] = {COIN_10, COIN_20, COIN_50, COIN_100, COIN_200};	// Definition der Münzwertigkeit als Array
uint8_t rueckgeldAnzahl[PRODUCT_AMOUNT] = {0,0,0,0,0};									// wie viele Muenzen je Sorte zurueck

uint8_t eingabeCode = 0;
uint8_t anzahlZiffern = 0;
uint16_t eingabeTimer = 0;

bool lastButtonState[PRODUCT_AMOUNT] = {false, false, false, false, false};				// false = nicht gedrückt 

uint16_t guthabenCent = 0;		// Eventueller Überlaufschutz?							// Guthaben variable bis 65535 cent
uint16_t wartezeit = 0;																	// Anzeigezeit in 10ms-Schritten

bool timertick;				// Bit-Botschaft alle 0,111ms (Timer-Interrupt)
bool takt100ms;             // Bit-Botschaft alle 100ms
volatile bool takt10ms;				// Bit-Botschaft alle 10ms

char button_old = '\0';		// Taste im letzten 10ms-Zyklus
char button_new = '\0';		// nur bei NEUEM Tastendruck != '\0'
uint16_t geldTimer = 0;		// Restzeit Geldeinwurf in 10ms-Schritten
uint8_t product = 0;		// gewaehltes Produkt 1..5 (0 = keins)

// ================================ Pinzuweisungen ===============================================================================
#define ROWS_PORT   PORTD			// Zeilen der Tastermatrix (PD4-PD7)
#define ROWS_DDR    DDRD
#define ROWS_PIN    PIND

#define COLS_PORT   PORTD			// Cols der Taster Matrix
#define COLS_DDR    DDRD
#define COLS_PIN    PIND

#define DDR_SPI DDRB				// SPI Kommunikation
#define DD_MOSI PB3					// SPI Kommunikation
#define DD_SCK PB5					// SPI Kommunikation
#define SS_PIN PB2					// SPI Kommunikation

// ================================ Mode-Belegung ===============================================================================
#define MODE_IDLE       0   // Mode 0: Idle / Hauptmenü
#define MODE_AUSWAHL    1   // Mode 1: Produktauswahl und Preisanzeige
#define MODE_GELD       2   // Mode 2: Geldeinwurf (30 s Timer)
#define MODE_RUECKGELD  3   // Mode 3: Rückgeld (Greedy)
#define MODE_AUSGABE    4   // Mode 4: Produktausgabe

#define MODE_TEST_AUSWAHL 5	// Mode 5: Testen ob SPI Befehlübertragung funktioniert

// ================================ Algemeine Funktionen ===============================================================================
void init(void);
void initTimer(void);
void initPorts(void);
// ================================ Numpad Funktionen =================================================================================
char NumpadReadInput(void);					// Numpad eingabe lesen
void NumpadStockDecrease(void);				// Numpad Auswahl verarbeiten (veringert die Anzahl der verfügbaren Objekte)
void NumpadBuzzer(void);					// Buzzer betätigung bei knopfdruck
uint8_t NumpadProduktSuchen(uint8_t code);
// ================================ Münzerkennung ======================================================================================
void CashReadInput(void);					// Über den Takt wird zb alle 10 ms der Münzen input zwischen gespeichert und weitergegeben
void CashCalcChange(void);					// Berechnen des Rückgeldes
//================================ Motor ======================================================================================
void MotorSelection(void);					// Auswahl des anzusprechenden Motors
// ================================ SPI-Komunikation ======================================================================================
void SPI_MasterInit();						// Initialisierung der master seite und  
uint8_t SPI_masterTransmit(uint8_t cData);
void SPI_sendString(char* str);
void SPI_sendCommandParameter(const char* commmand, uint16_t wert);
// ================================ Produkttabelle ======================================================================================
const char ProductNames [PRODUCT_AMOUNT][8] = {"Haribo","Hanuta","Riegel","Cola","RedBull"};
uint16_t ProductPrices [PRODUCT_AMOUNT] = {80,120,150,200,250};
uint8_t ProductPos[PRODUCT_AMOUNT][2] = {{1,1},{1,2},{1,3},{2,1},{2,2}};	// {2,1} -> x:1 y:2
uint8_t ProductStock[PRODUCT_AMOUNT] = {3,2,5,2,7};	

int main(void)
{
	init();	
	mode = MODE_IDLE;
	//SPI_sendCommandParameter("1",0);		// SPI Kommunikation -> Display Zeigt IDLE screen an
	//mode = MODE_TEST_AUSWAHL;
	while (1){
		if(takt10ms == true){
			takt10ms = false;	
			char button = NumpadReadInput();	// aktuelle Taste lesen
			button_new = '\0';
			
			if (button != button_old){			// Flanke: Taste hat sich geaendert
				button_new = button;
			}
			button_old = button;
			
			
			switch(mode){
			
				//================ Hauptmenü ================================================================================================
				case(MODE_IDLE):
				
				if(idleCheck != true){
					SPI_sendCommandParameter("1",0);		// SPI Kommunikation -> Display Zeigt IDLE screen an
					idleCheck = true;
				}
				if(button_new == '\0'){break;}
					eingabeCode = 0;
					anzahlZiffern = 0;
					product = 0;
					idleCheck = false;
					mode = MODE_AUSWAHL;
				
				//================ Produktauswahl/ Preisanzeige ================================================================================
				case(MODE_AUSWAHL):
				
					if(auswahlCheck != true)
					{
						auswahlCheck = true;
					}
					if (button_new >= '0' && button_new <= '9' && anzahlZiffern < 2)
					{
						eingabeCode = eingabeCode * 10 + (button_new - '0');	// 1 -> 1, dann 2 -> 12
						SPI_sendCommandParameter("2",eingabeCode);			// 
						anzahlZiffern++;
						
						if(anzahlZiffern == 1)
						{
							eingabeTimer = ANZEIGE_ZEIT;	// 2s-Countdown starten
						}
						
						if (anzahlZiffern == 2)
						{
							eingabeTimer = 0;				// 2s-Countdown stoppt
							product = NumpadProduktSuchen(eingabeCode);		// 0 = gibt es nicht
							if (product == 0)
							{							// ungueltig -> neu eingeben
								eingabeCode = 0;
								anzahlZiffern = 0;
							}
							else {
								SPI_sendCommandParameter("3", product - 1);
								_delay_ms(1000);	// Produkt anzeigen fuer 1 Sekunde
								guthabenCent = 0;			// Bezahlvorgang neu starten
								auswahlCheck = false;
								geldCheck = false;
								geldTimer = GELD_ZEIT;		// 30s-Countdown fuer Geldeinwurf
								mode = MODE_GELD;
							}
						}
					}
					else if (button_new == '#' && product != 0){	// bestaetigen
						guthabenCent = 0;
						auswahlCheck = false;
						geldTimer = GELD_ZEIT;						// 30s-Countdown starten
						mode = MODE_GELD;
					}
					else if (button_new == '*'){					// abbrechen
						product = 0;
						auswahlCheck = false;
						SPI_sendCommandParameter("1", 0);
						mode = MODE_IDLE;
					}
					
					if(eingabeTimer > 0)
					{
						eingabeTimer--;
						if(eingabeTimer == 0 && anzahlZiffern == 1)
						{
							eingabeCode = 0;
							anzahlZiffern = 0;
							product = 0;
							SPI_sendCommandParameter("1", 0);	//Display zurück auf Hauptmenü
						}
					}
				break;
				
				//================ Geldeinwurf ================================================================================================
				case(MODE_GELD):{
					uint16_t preis = ProductPrices[product -1];			// Preis des gewaehlten Produkts
					
					if (geldCheck != true){								// nur einmal beim Betreten von Mode 2
						geldCheck = true;
						SPI_sendCommandParameter("4", preis);			// Display: "Rest: 1,20 EUR"
					}
					
					uint16_t guthabenVorher = guthabenCent;				// Guthaben vor dem Abfragen merken
					CashReadInput();									// Muenzen abfragen (mit Flanke)
					
					if (guthabenCent != guthabenVorher){				// nur wenn eine neue Muenze kam
						geldTimer = GELD_ZEIT;							// 30s-Timeout neu starten
						if (guthabenCent < preis){
							SPI_sendCommandParameter("4", preis - guthabenCent);	// Restbetrag anzeigen
						}
						else {
							SPI_sendCommandParameter("4", 0);			// alles bezahlt
						}
					}
					
					if (guthabenCent >= preis){							// genug Geld eingeworfen
						CashCalcChange();								// Rueckgeld einmal berechnen
						wartezeit = ANZEIGE_ZEIT;						// 2s Rueckgeld-Anzeige
						geldCheck = false;
						mode = MODE_RUECKGELD;
					}
					else if (button_new == '*' || geldTimer == 0){		// Abbruch oder 30s abgelaufen
						// eingeworfenes Geld zurueckgeben (spaeter)
						product = 0;
						geldCheck = false;
						mode = MODE_IDLE;								// idleCheck sendet automatisch "1"
					}
					else {
						geldTimer--;									// 10ms weniger Restzeit
					}
				}
				break;
				//================ Rückgeldausgabe ================================================================================================
				case(MODE_RUECKGELD):
				if (rueckgelCheck != true){
					rueckgelCheck = true;
				}
					if (wartezeit > 0){
						wartezeit--;				// Rueckgeld 2s anzeigen lassen
					}
					else {
						NumpadStockDecrease();		// Bestand -1
						MotorSelection();			// spaeter: Motor fuer ProductPos ansteuern
						rueckgelCheck = false;
						wartezeit = ANZEIGE_ZEIT;
						mode = MODE_AUSGABE;
					}				
				break;
				//================ Produktausgabe ================
				case(MODE_AUSGABE):
				if (ausgabeCheck != true){
					ausgabeCheck = true;
				}
				if (wartezeit > 0){
					wartezeit--;				// "Bitte entnehmen" 2s anzeigen
				}
				else {
					product = 0;				// alles fuer den naechsten Kunden zuruecksetzen
					guthabenCent = 0;
					ausgabeCheck = false;
					mode = MODE_IDLE;
				}				
				break;
				//================ Test ===================
				case(MODE_TEST_AUSWAHL):
				product = 1;
				_delay_ms(5000);
				SPI_sendCommandParameter("3",1); //Produkt Hanuta sollte auf dem Display erscheinen
				mode = MODE_AUSWAHL;
				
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
	SPI_MasterInit();
	sei();			// Gennerelle Interupts einschalten
}
void initTimer(){
	    TCCR2A = 0;                     // Timer 2 auf "Normal Mode": Basistakt
	    TCCR2B |= (1<<CS21);          // mit Prescaler /8 betreiben
	    TIMSK2 |= (1<<TOIE2);         // Overflow-Interrupt aktivieren
}
void initPorts(){
	//=============== Numpad Pins ===============
	// Zeilen PD4 bis PD7 als Ausgang, alle HIGH
	ROWS_DDR  |= 0xF0;
	ROWS_PORT |= 0xF0;
		
	// Spalten PD1 bis PD3 als Eingang mit Pull-Ups
	COLS_DDR  &= ~((1<<PD1) | (1<<PD2) | (1<<PD3));
	COLS_PORT |=  (1<<PD1) | (1<<PD2) | (1<<PD3);
	
	//=============== Münzen Pins ===============
	// PC0..PC4 als Eingang (0)
	DDRC &= ~((1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4));
	// Interne Pull-Ups aktivieren (1) -> Ruhezustand ist HIGH
	PORTC |= (1 << PC0) | (1 << PC1) | (1 << PC2) | (1 << PC3) | (1 << PC4);
	
	
	//=============== SPI-Pins ===============
	//
}
char NumpadReadInput(void){
	char pressedKey = '\0';			// Standard Tastendruck rückgabe und abgleich = 0
	
	for (uint8_t row = 0; row < 4; row++){		// Jeden Zyklus wird eine Zeile aktiv angesteuert und prüft ob dort eine Taste gedrückt wurde
		ROWS_PORT |= 0xF0;				// Alle Zeilen (PD4-PD7) HIGH
		ROWS_PORT &= ~(1 << (row+4));	// Aktuelle Zeile auf LOW
		_delay_us(10);					// Kurze Wartezeit für Pegelwechsel
		
		for (uint8_t col = 0; col < 3; col++){	// Jeden Zyklus wird eine Spalte abgefragt
			
			if (!(COLS_PIN & (1<<(col+1)))){	// Der Taster der Im Zyklus angesprochen wird auf einen Low zustand abgefragt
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

uint8_t NumpadProduktSuchen(uint8_t eingabeCode){
	for (uint8_t i = 0; i < PRODUCT_AMOUNT; i++){
		uint8_t posCode = ProductPos[i][0] * 10 + ProductPos[i][1];	// erste Ziffer*10 + zweite Ziffer
		if (posCode == eingabeCode && ProductStock[i] > 0){
			return i + 1;		// Produktnummer 1..5
		}
	}
	return 0;					// keine Position / ausverkauft
}

void NumpadStockDecrease(){
	// nur wenn ein Produkt gewaehlt ist UND noch Bestand da ist
	if (product != 0 && ProductStock[product - 1] > 0){
		ProductStock[product - 1]--;	// Produkt 1..5 -> Index 0..4
	}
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

void CashCalcChange(void){
	uint16_t rueckgeld = guthabenCent - ProductPrices[product - 1];

	for (int8_t i = 4; i >= 0; i--){
		rueckgeldAnzahl[i] = rueckgeld / CashValues[i];		// Wie oft passt der Größte Münzenwert in das Rückgeld
		rueckgeld = rueckgeld % CashValues[i];				// Wie viel geld muss danach noch rückerstattet werden
	}
}

void MotorSelection(void){
	
}

void SPI_MasterInit(void){
		DDR_SPI |= (1<<DD_MOSI) | (1<<DD_SCK) | (1<<SS_PIN);	// MOSI, SCK, SS als Ausgang
		DDR_SPI &= ~(1<<PB4);								// MISO als Eingang
		PORTB   |= (1<<SS_PIN);								// SS HIGH = Slave nicht ausgewaehlt
	
	SPCR = (1<<SPE) | (1<<MSTR) | (1<<SPR1) | (1<<SPR0);	// SPI an, Master, F_CPU/128
}

uint8_t SPI_masterTransmit(uint8_t cData){
	SPDR = cData;
	while(!(SPSR & (1<<SPIF)));		//Warten bis die Übertragung fertig ist
	return SPDR;
}

void SPI_sendString(char *str){
	PORTB &= ~(1<<SS_PIN);		// Slave auswaehlen (SS LOW)
	_delay_us(10);
	
	while(*str != '\0'){
		SPI_masterTransmit((uint8_t)* str);
		str++;
	}
	SPI_masterTransmit('\0');	//String-Ende markieren
	
	_delay_us(10);
	PORTB |= (1<<SS_PIN);		// Slave abwaehlen (SS HIGH)
}

void SPI_sendCommandParameter(const char *command, uint16_t wert)
{
	char msg[16];
	snprintf(msg, sizeof(msg), "%s:%u", command, wert);
	SPI_sendString(msg);      // z.B. "1:3\0"
}