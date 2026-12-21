/*
 * slaveV5.c
 *
 * Created: 16.12.2026 11:56:08
 *  Author: Jan Blaschur
 */ 

#ifndef F_CPU					// optional definieren
#define F_CPU 18432000UL		// MiniMEXLE mit 18.432 MHz Quarz, statt 12288000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include "lcd_lib_de.h"

#define BUFF_SIZE 16

int COMMAND_NR = 0;

volatile char rx_buffer[BUFF_SIZE];
volatile uint8_t rx_index = 0;
volatile uint8_t msg_ready = 0;
void initDisplay();
void DisplayIdle();
void befehlAusfuehren(uint8_t cmd, uint16_t wert);
void DisplayShowProductPrice(uint16_t ProductPrice);
void DisplayShowCash(uint16_t RemaningAmount);

void showButtonPress(uint16_t wert);
void showProduct(uint16_t wert);
void showProductPrice(uint16_t wert);
void bringProduct(uint16_t wert);
void showCash(uint16_t wert);
int readInput();

// ================================ Produkttabelle ======================================================================================
const char ProductNames [5][8] = {"Haribo","Hanuta","Riegel","Cola","RedBull"};
uint16_t ProductPrices [5] = {80,120,150,200,250};
uint16_t ProductPos[5][2] = {{1,1},{1,2},{1,3},{2,1},{2,2}};
	

static void SPI_slaveInit(void){
	DDRB |= (1 << PB4);		//MISO PB4
	DDRB &= ~((1 << PB2) | (1 << PB3) | (1 << PB5));	//SS PB2, MOSI PB3,SCK PB5
	
	SPCR = (1 << SPE) | (1 << SPIE);	// SPI aktivieren und Interrupt bei fertigem Byte (SPIE) freigeben
}

ISR(SPI_STC_vect){
	char received = (char)SPDR;
	if(rx_index < (BUFF_SIZE - 1)){
		rx_buffer [rx_index++] = received;
		
		if(received == '\0'){
			msg_ready = 1;
			rx_index = 0;
		}
	}
	else
	{
		rx_buffer[BUFF_SIZE - 1] = '\0';
		msg_ready = 1;
		rx_index = 0;
	}
}



int main(void){
	char text[BUFF_SIZE];
	SPI_slaveInit();
	sei();		//globale Interrupts aktivieren
	initDisplay();
	DisplayIdle();
	while(1)
	{
		if(msg_ready)
		{
			cli();
			strncpy(text, (const char*)rx_buffer, BUFF_SIZE - 1);
			msg_ready = 0;
			sei();
			
			char *sep = strchr(text, ':');
			if (sep != NULL) {
				*sep = '\0';
				uint8_t cmd = (uint8_t)atoi(text);
				uint16_t wert = (uint16_t)atoi(sep + 1);
				befehlAusfuehren(cmd, wert);
			}
			/*cli();
			strcpy(text,(const char*)rx_buffer);
			msg_ready = 0;
			sei();
			COMMAND_NR = atoi(text);
			switch (COMMAND_NR)
			{
				case (1):
					DisplayIdle();
					break;
				
				case (2):
					showProduct();
					break;
				
				case(3):
					bringProduct();
					break;
					
				case (4):
					showCash();
					break;
			}*/
		}
	}
}

void initDisplay()
{
	lcd_init(PIN_EN1);
	
	lcd_gotoxy(0,0);
	lcd_putstr("- SPI test -");
	_delay_ms(2000);
}

void DisplayIdle(){
	lcd_select(PIN_EN1);
	lcd_gotoxy(0,0);					// Cursor auf 1. Zeile, 1. Zeichen
	lcd_putstr("=====Produkt====");		// Ausgabe Festtext: 16 Zeichen
	
	lcd_gotoxy(1,0);					// Cursor auf 2. Zeile, 1. Zeichen
	lcd_putstr("=====Auswahl====");		// Ausgabe Festtext: 16 Zeichen
}

void befehlAusfuehren(uint8_t cmd, uint16_t wert)
{
	switch (cmd)
	{
		case 1:  DisplayIdle();   break;
		case 2:  showButtonPress(wert);  break;			
		case 3:  showProduct(wert);  break;
		case 4:  showCash(wert); break;
		//case 5:  showChange(wert); break;			// <------------------------------------        HIER FEHLT EINE FUNKTION
		case 6:  bringProduct(wert); break;
	}
}
void showButtonPress(uint16_t wert)
{
	char buffer[17];
	lcd_select(PIN_EN1);
	snprintf(buffer, sizeof(buffer), "Fach-Nr.: %-2u", wert);  // z.B. "Fach-Nr.: 21"
	lcd_clearline(1);
	lcd_gotoxy(1,0);                 // Zeile 2, Zeile 1 bleibt stehen
	lcd_putstr(buffer);
}

void DisplayShowProductPrice(uint16_t ProductPrice){
	uint16_t euro = ProductPrice / 100;					// Preis des Produkts aus Cent in Euro umrechnen
	uint16_t cents = ProductPrice % 100;				// Preis des Produkts aus Cent in Cent berechnen
	char buffer[16];									// Definieren eines Char arrays mit 16 stellen
	sprintf(buffer, "Preis: %u,%.2u EUR", euro,cents);	// %d -> Betrag in Euro %02d -> Betrag in Cent in format 5cent -> 05
	
	lcd_clearDisplay();
	lcd_gotoxy(0,0);					// Cursor auf 1. Zeile, 1. Zeichen
	lcd_putstr(buffer);					// Ausgabe Festtext: 16 Zeichen
}

void DisplayBringProduct(uint16_t Product)
{
	char buf[16];
	uint8_t i = Product;
	snprintf(buf, sizeof(buf), "%u,%u", (unsigned)ProductPos[i][0], (unsigned)ProductPos[i][1]);
	lcd_gotoxy(0,0);
	lcd_putstr("gewählte Produktposition");
	lcd_gotoxy(1,0);
	lcd_putstr(buf);
}

void DisplayShowCash(uint16_t RemaningAmount){
	uint16_t euro = RemaningAmount / 100;
	uint16_t cents = RemaningAmount % 100;
	
	char buffer[17];									// Definieren eines Char arrays mit 16 stellen
	
	sprintf(buffer, "Rest: %d,02f EUR", euro,cents);	// %d -> Betrag in Euro %02d -> Betrag in Cent in format 5cent -> 05
	lcd_clearline(1);
	lcd_gotoxy(1,0);					// Cursor auf 2. Zeile, 1. Zeichen
	lcd_putstr(buffer);					// Ausgabe Festtext: 16 Zeichen
}

void showProduct(uint16_t wert)
{
	int ProductNR = wert;
	
	lcd_select(PIN_EN1);
	lcd_clearDisplay();
	_delay_us(2000);
	lcd_gotoxy(0,0);
	lcd_putstr((char*)ProductNames[ProductNR]);
	
}

void showProductPrice(uint16_t wert)
{
	int ProductNR = wert;
	
	lcd_select(PIN_EN1);
	DisplayShowProductPrice(ProductPrices[ProductNR]);
}

void bringProduct(uint16_t wert)
{
	int ProductNR = wert;
	
	lcd_select(PIN_EN2);
	DisplayBringProduct(ProductNR);
	
}

void showCash(uint16_t wert)
{
	int CashReturn = wert;
	
	lcd_select(PIN_EN1);
	DisplayShowCash(CashReturn);
}

/*int readInput()
{
	char MasterInput[BUFF_SIZE];
	if(msg_ready)
	{
		cli();
		strcpy(MasterInput,(const char*)rx_buffer);
		msg_ready = 0;
		sei();
		int Input = atoi(MasterInput);
		return Input;
	}
}*/