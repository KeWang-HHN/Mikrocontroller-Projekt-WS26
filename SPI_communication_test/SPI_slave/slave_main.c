/*
 * slave_main.c
 *
 * Created: 28.11.2026 12:43:29
 *  Author: kevin
 */ 

#ifndef F_CPU					// optional definieren
#define F_CPU 18432000UL		// MiniMEXLE mit 18.432 MHz Quarz, statt 12288000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include <string.h>
#include <stdint.h>
#include "lcd_lib_de.h"

#define BUFF_SIZE 16

volatile char rx_buffer[BUFF_SIZE];
volatile uint8_t rx_index = 0;
volatile uint8_t msg_ready = 0;
void initDisplay();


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
	_delay_ms(2000);
	while(1)
	{
		//while (PINB & (1 << PB2));	//Warten bis SS auf low ist
		if(msg_ready)
		{
			cli();
			strcpy(text,(const char*)rx_buffer);
			msg_ready = 0;
			sei();
			lcd_select(PIN_EN1);
			lcd_clearDisplay();
			_delay_us(2000);
			lcd_select(PIN_EN2);
			lcd_clearDisplay();
			_delay_us(2000);
			lcd_select(PIN_EN1);
			lcd_gotoxy(1,0);
			lcd_putstr(text);
			_delay_us(2000);
			lcd_select(PIN_EN2);
			lcd_gotoxy(1,0);
			lcd_putstr(text);
			_delay_ms(1000);
			lcd_select(PIN_EN1);
			lcd_clearDisplay();
			_delay_us(2000);
			lcd_select(PIN_EN2);
			lcd_clearDisplay();
			_delay_us(2000);
			lcd_select(PIN_EN1);
			lcd_putstr("Hilfe");
			lcd_select(PIN_EN2);
			lcd_putstr("OK ;D");
			_delay_ms(1000);
		}
	}
}

void initDisplay()
{
	lcd_init(PIN_EN1);
	lcd_init(PIN_EN2);
	
	lcd_select(PIN_EN1);
	lcd_gotoxy(0,0);
	lcd_putstr("- SPI test - 1");
	_delay_us(2000);
	
	lcd_select(PIN_EN2);
	lcd_gotoxy(0,0);
	lcd_putstr("- SPI test - 2");
	_delay_us(2000);
}

