/*
 * slave.c  (Snackautomat V4 - Slave)
 *
 * Created: 06.12.2026 19:04:29
 *  Author: kevin
 *
 * Aufgabe des Slaves:
 *   - Nachrichten vom Master per SPI empfangen (Interrupt, String mit '\0')
 *   - Nachricht auswerten und auf den beiden LCDs anzeigen
 *       LCD1 (Enable PD7): Kundenanzeige (Produkt, Preis, Guthaben)
 *       LCD2 (Enable PD1): Ausgabe / Bedienhinweise
 *
 * SPI-Protokoll: erstes Zeichen = Befehl, danach optional eine Zahl
 *   "I" Idle | "P<nr>" Produkt | "E<nr>" ausverkauft | "G<cent>" Guthaben
 *   "R<cent>" Rueckgeld | "A<nr>" Ausgabe | "X" Abbruch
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
#include "lcd_lib_de.h"			// Version mit zwei Displays (lcd_select, PIN_EN1/PIN_EN2)

#define BUFF_SIZE 16
#define LCD_BREITE 16

// ================================ SPI-Empfang ======================================================================================
volatile char rx_buffer[BUFF_SIZE];		// wird in der ISR gefuellt
volatile uint8_t rx_index = 0;
volatile uint8_t msg_ready = 0;			// 1 = vollstaendige Nachricht im Puffer

// ================================ Produkttabelle (muss zum Master passen!) ==========================================================
const char ProductNames [5][8] = {"Haribo","Hanuta","Riegel","Cola","RedBull"};
uint16_t ProductPrices [5] = {80,120,150,200,250};
uint16_t ProductPos[5][2] = {{1,1},{1,2},{1,3},{2,1},{2,2}};

uint8_t aktProdukt = 0;					// zuletzt vom Master gemeldetes Produkt (1..5)

// ================================ Funktionen ======================================================================================
static void SPI_slaveInit(void);
void initDisplay(void);
void lcdZeile(uint8_t en, uint8_t zeile, const char *text);
void centAlsText(char *buf, uint8_t len, uint16_t cent);
void befehlAusfuehren(char cmd, uint16_t wert);

void DisplayIdle(void);
void DisplayProdukt(uint8_t nr);
void DisplayAusverkauft(uint8_t nr);
void DisplayGuthaben(uint16_t cent);
void DisplayRueckgeld(uint16_t cent);
void DisplayAusgabe(uint8_t nr);
void DisplayAbbruch(void);


static void SPI_slaveInit(void){
	DDRB |= (1 << PB4);									// MISO PB4 als Ausgang
	DDRB &= ~((1 << PB2) | (1 << PB3) | (1 << PB5));	// SS PB2, MOSI PB3, SCK PB5 als Eingang

	SPCR = (1 << SPE) | (1 << SPIE);	// SPI aktivieren (Slave) und Interrupt bei fertigem Byte (SPIE) freigeben
}

ISR(SPI_STC_vect){
	char received = (char)SPDR;
	if (rx_index < (BUFF_SIZE - 1)){
		rx_buffer[rx_index++] = received;

		if (received == '\0'){			// String-Ende -> Nachricht fertig
			msg_ready = 1;
			rx_index = 0;
		}
	}
	else								// zu lang: abschneiden
	{
		rx_buffer[BUFF_SIZE - 1] = '\0';
		msg_ready = 1;
		rx_index = 0;
	}
}


int main(void){
	char text[BUFF_SIZE];

	initDisplay();				// zuerst die Displays (lcd_init sperrt kurz die Interrupts)
	SPI_slaveInit();
	sei();						// globale Interrupts aktivieren

	while (1)
	{
		if (msg_ready)
		{
			cli();										// Puffer sofort kopieren, damit die ISR
			strcpy(text, (const char*)rx_buffer);		// schon die naechste Nachricht empfangen kann
			msg_ready = 0;
			sei();

			char cmd = text[0];							// Befehl, z.B. 'G'
			uint16_t wert = (uint16_t)atoi(&text[1]);	// Zahl dahinter, z.B. "50" -> 50
			befehlAusfuehren(cmd, wert);
		}
	}
}

void befehlAusfuehren(char cmd, uint16_t wert){
	switch (cmd)
	{
		case 'I': DisplayIdle();				break;
		case 'P': DisplayProdukt(wert);			break;
		case 'E': DisplayAusverkauft(wert);		break;
		case 'G': DisplayGuthaben(wert);		break;
		case 'R': DisplayRueckgeld(wert);		break;
		case 'A': DisplayAusgabe(wert);			break;
		case 'X': DisplayAbbruch();				break;
		default:								// unbekannte Nachricht zur Fehlersuche anzeigen
			lcdZeile(PIN_EN2, 0, "SPI unbekannt:");
			lcdZeile(PIN_EN2, 1, (char[]){cmd, '\0'});
			break;
	}
}

// ================================ Hilfsfunktionen LCD ==============================================================================
void initDisplay(void)
{
	lcd_init(PIN_EN1);
	lcd_init(PIN_EN2);

	lcdZeile(PIN_EN1, 0, "Snackautomat V4");
	lcdZeile(PIN_EN1, 1, "warte auf SPI...");
	lcdZeile(PIN_EN2, 0, "Slave bereit");
	lcdZeile(PIN_EN2, 1, "");
}

// Schreibt eine ganze Zeile (mit Leerzeichen auf 16 Zeichen aufgefuellt).
// So muss das Display nicht geloescht werden und nichts flackert.
void lcdZeile(uint8_t en, uint8_t zeile, const char *text)
{
	char buf[LCD_BREITE + 1];
	uint8_t i = 0;
	while (i < LCD_BREITE && text[i] != '\0'){
		buf[i] = text[i];
		i++;
	}
	while (i < LCD_BREITE){
		buf[i++] = ' ';
	}
	buf[LCD_BREITE] = '\0';

	lcd_select(en);
	lcd_gotoxy(zeile, 0);
	lcd_putstr(buf);
}

// 80 -> "0,80"   250 -> "2,50"
void centAlsText(char *buf, uint8_t len, uint16_t cent)
{
	snprintf(buf, len, "%u,%02u", cent / 100, cent % 100);
}

// ================================ Anzeigen ==========================================================================================
void DisplayIdle(void){
	aktProdukt = 0;
	lcdZeile(PIN_EN1, 0, "==Snackautomat==");
	lcdZeile(PIN_EN1, 1, "Produkt 1-5 ?");
	lcdZeile(PIN_EN2, 0, "1Hari 2Hanu 3Rie");
	lcdZeile(PIN_EN2, 1, "4Cola 5RedBull");
}

void DisplayProdukt(uint8_t nr){
	if (nr < 1 || nr > 5) return;
	aktProdukt = nr;

	char zeile[LCD_BREITE + 1];
	char preis[8];
	centAlsText(preis, sizeof(preis), ProductPrices[nr - 1]);

	snprintf(zeile, sizeof(zeile), "%u: %s", nr, ProductNames[nr - 1]);
	lcdZeile(PIN_EN1, 0, zeile);
	snprintf(zeile, sizeof(zeile), "Preis %s EUR", preis);
	lcdZeile(PIN_EN1, 1, zeile);

	lcdZeile(PIN_EN2, 0, "# = bestaetigen");
	lcdZeile(PIN_EN2, 1, "* = abbrechen");
}

void DisplayAusverkauft(uint8_t nr){
	if (nr < 1 || nr > 5) return;
	lcdZeile(PIN_EN1, 0, ProductNames[nr - 1]);
	lcdZeile(PIN_EN1, 1, "ausverkauft!");
}

void DisplayGuthaben(uint16_t cent){
	char zeile[LCD_BREITE + 1];
	char betrag[8];

	centAlsText(betrag, sizeof(betrag), cent);
	snprintf(zeile, sizeof(zeile), "Bezahlt %s", betrag);
	lcdZeile(PIN_EN1, 0, zeile);

	if (aktProdukt >= 1 && aktProdukt <= 5 && cent < ProductPrices[aktProdukt - 1]){
		centAlsText(betrag, sizeof(betrag), ProductPrices[aktProdukt - 1] - cent);
		snprintf(zeile, sizeof(zeile), "Fehlt   %s", betrag);
		lcdZeile(PIN_EN1, 1, zeile);
	}

	lcdZeile(PIN_EN2, 0, "Muenze einwerfen");
	lcdZeile(PIN_EN2, 1, "* = abbrechen");
}

void DisplayRueckgeld(uint16_t cent){
	char zeile[LCD_BREITE + 1];
	char betrag[8];

	centAlsText(betrag, sizeof(betrag), cent);
	lcdZeile(PIN_EN1, 0, "Bezahlt - Danke");
	snprintf(zeile, sizeof(zeile), "Rueckgeld %s", betrag);
	lcdZeile(PIN_EN1, 1, zeile);
	lcdZeile(PIN_EN2, 0, "");
	lcdZeile(PIN_EN2, 1, "");
}

void DisplayAusgabe(uint8_t nr){
	if (nr < 1 || nr > 5) return;
	char zeile[LCD_BREITE + 1];

	lcdZeile(PIN_EN1, 0, "Ausgabe:");
	lcdZeile(PIN_EN1, 1, ProductNames[nr - 1]);

	lcdZeile(PIN_EN2, 0, "Ausgabeposition");
	snprintf(zeile, sizeof(zeile), "Reihe %u Fach %u", ProductPos[nr - 1][0], ProductPos[nr - 1][1]);
	lcdZeile(PIN_EN2, 1, zeile);
}

void DisplayAbbruch(void){
	aktProdukt = 0;
	lcdZeile(PIN_EN1, 0, "Abgebrochen");
	lcdZeile(PIN_EN1, 1, "Geld zurueck");
	lcdZeile(PIN_EN2, 0, "");
	lcdZeile(PIN_EN2, 1, "");
}
