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

#include <avr/io.h>
#include <util/delay.h>
#include <stdio.h>
#include "lcd_lib_de.h"
// ================================ Globale variablen ===============================================================================
unsigned char modus       = 0;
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
void NumpadReadInput(void);					// Numpad eingabe lesen
void NumpadSelection(void);					// Numpad Auswahl verarbeiten (Nummer, Position, Preis, evntl.Bestand zu verfügung stellen)
void NumpadBuzzer(void);					// Buzzer betätigung bei knopfdruck
//================================ Münzerkennung ======================================================================================
void CashReadInput(void);					// Art der eingeworfenen Münze bestimmen 
void CashCalcInput(void);					// Berechnen des Geldwertes
void CashCompare(void);						// Preis des Produkt x mit eingeworfenem Geld vergleichen, dabei abwegen ob Cash >= Price -> Produkt ausgeben oder Cash < Price -> Restbetrag anzeigen
void CashCalcChange(void);					// Berechnen des Rückgeldes 
//================================ Münzerkennung ======================================================================================
void MotorSelection(void);					// Auswahl des anzusprechenden Motors
//================================ Master======================================================================================
void SPI_MasterInit();
uint8_t SPI_masterTransmit(uint8_t cData);
void SPI_sendString(char* str);


int main(void)
{
	init();
	
    while (1) 
    {
		switch(mode){
			//================ Hauptmenü ================
			case(0):	
			DisplayIdle();	
			NumpadReadInput();				
			break;
			//================ Produktauswahl/ Preisanzeige ================
			case(1):				;
			break;
			//================ Geldeinwurf ================
			case(2):				;
			break;
			//================ Rückgledausgabe ================
			case(3):				;
			break;
			//================ Produktausgabe ================
			case(4):
			break;
		}
		
    }
}

void init(void){
	initDisplay();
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

void DisplayShowCash(uint16_t RemaningAmount){
	uint16_t euro = RemaningAmount / 100;
	uint16_t cents = RemaningAmount % 100;
	
	char buffer[16];									// Definieren eines Char arrays mit 16 stellen
	
	sprintf(buffer, "Restbetrag: %d,02f", euro,cents);	// %d -> Betrag in Euro %02d -> Betrag in Cent in format 5cent -> 05
	lcd_clearline(1);
	lcd_gotoxy(1,0);					// Cursor auf 2. Zeile, 1. Zeichen
	lcd_putstr(buffer);					// Ausgabe Festtext: 16 Zeichen
}

void SPI_sendString(char *str){
	PORTB &= ~(1 << SS_PIN);	//Slave aktivieren
	_delay_us(10);
	
	while(*str != '\0'){
		SPI_masterTransmit((uint8_t)* str++);
		_delay_us(100);
	}
	SPI_masterTransmit('\0');	//String-Ende markieren
	_delay_us(10);
	PORTB |= (1<<SS_PIN);		//Slave deaktivieren
}