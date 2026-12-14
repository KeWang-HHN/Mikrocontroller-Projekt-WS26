/*
 * SPI_communication_test.c
 *
 * Created: 28.11.2026 11:38:19
 * Author : kevin
 */ 

#ifndef F_CPU					// optional definieren
#define F_CPU 18432000UL		// MiniMEXLE mit 18.432 MHz Quarz, statt 12288000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>
#include "lcd_lib_de.h"

#define DDR_SPI DDRB
#define DD_MOSI PB3
#define DD_SCK PB5
#define SS_PIN PB2

void SPI_MasterInit();
uint8_t SPI_masterTransmit(uint8_t cData);
void SPI_sendString(char* str);

void counterDisplay();		//wird das benutzt?


int main(void)
{
    SPI_MasterInit();
	uint8_t counter = 0;
	char buffer[32];
	_delay_ms(2000);	//Warten bis Slave fertig initialisiert hat
    while (1) 
    {
		
		SPI_sendString("What");
		_delay_ms(2000);
		SPI_sendString("is");
		_delay_ms(2000);
		SPI_sendString("going");
		_delay_ms(2000);
		SPI_sendString("on");
		_delay_ms(2000);
		//while(1)
		//{
			//SPI_sendString(snprintf(buffer, sizeof(buffer), "%d", counter));
			//counter++;
			//_delay_us(10000);
		//}
    }
}

void SPI_MasterInit(void){
	DDR_SPI = (1<<DD_MOSI) | (1<<DD_SCK) | (1<<SS_PIN);	//MOSI PB3,SCK PB5, SS PB2
	DDR_SPI &= ~(1<<PB4);
	PORTB |= (1<<SS_PIN);	//SS auf HIGH
	
	SPCR = (1<<SPE) | (1<<MSTR) | (1<<SPR0);	//SPI aktivieren, Master-Modus, Takt = F_CPU / 16
}

uint8_t SPI_masterTransmit(uint8_t cData){
	SPDR = cData;
	while(!(SPSR & (1<<SPIF)));		//Warten bis die Übertragung fertig ist
	return SPDR;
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

