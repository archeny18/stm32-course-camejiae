//Este archivo es la interfaz del RTC DS1307 (pregunta 4). Está en el I2C1 (dirección 0x68)
//y se usa en polling. Desde afuera se puede poner y leer la hora y la fecha.
//Registros que se usan (todos en BCD):
//  0x00 segundos (bit 7 = CH, en 1 el reloj está detenido)   0x01 minutos   0x02 horas (bit 6 = 0 -> 24 h)
//  0x04 día del mes                                          0x05 mes       0x06 año (00 a 99)
//------------------------------------------------------------------------------------

#ifndef DS1307_H //Pregunta si DS1307_H todavía no se ha definido, para no incluir el archivo dos veces.
#define DS1307_H //Lo define, así la próxima vez se salta todo el archivo.

#include <stdbool.h>        //Permite usar el tipo bool (true/false).
#include <stdint.h>         //Permite usar uint8_t.
#include "stm32f4xx_hal.h"  //Trae el tipo HAL_StatusTypeDef.

//Todas devuelven HAL_OK si el DS1307 respondió.
HAL_StatusTypeDef ds1307_set_time(uint8_t h, uint8_t m, uint8_t s);        //pone la hora (24 h) y deja el reloj corriendo
HAL_StatusTypeDef ds1307_get_time(uint8_t *h, uint8_t *m, uint8_t *s);     //lee la hora
HAL_StatusTypeDef ds1307_set_date(uint8_t d, uint8_t mes, uint8_t a);      //pone la fecha (el año va de 00 a 99)
HAL_StatusTypeDef ds1307_get_date(uint8_t *d, uint8_t *mes, uint8_t *a);   //lee la fecha

//Se llama una vez al arrancar. Solo lee; si el bit CH estaba en 1 (oscilador detenido) lo pone
//en 0 sin cambiar la hora ni la fecha, y devuelve true para avisar que hay que configurar la hora.
bool ds1307_init(void);

#endif
