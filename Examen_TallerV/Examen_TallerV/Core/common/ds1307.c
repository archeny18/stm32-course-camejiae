//Aquí está el driver del DS1307. Escribe y lee la hora y la fecha con HAL_I2C_Mem_Write() y
//HAL_I2C_Mem_Read(), que mandan primero el número del registro y después los datos. El DS1307
//avanza solo al registro siguiente, así que con una sola transferencia se leen o escriben 3.

//Los números en el DS1307 van en BCD, por eso hay dos funciones que pasan de decimal a BCD
//y al revés. La hora solo se escribe con los comandos settime y setdate, nunca al arrancar.
//------------------------------------------------------------------------------------

#include "ds1307.h"   //Los prototipos de este módulo.
#include "i2c.h"      //Trae hi2c1, el bus donde está el RTC.

#define DS1307_ADDR     (0x68U << 1)   //la HAL pide la dirección de 7 bits corrida un bit a la izquierda
#define DS1307_TIMEOUT  100U           //lo máximo que se espera cada transferencia, en ms

//Pasa un número de 0 a 99 a BCD, donde cada cifra decimal va en 4 bits. Por ejemplo, 45 -> 0x45
static uint8_t a_bcd(uint8_t valor)
{
    return (uint8_t)(((valor / 10U) << 4) | (valor % 10U));   //las decenas en los 4 bits altos y las unidades en los bajos
}

//Pasa de BCD a decimal. Por ejemplo, 0x45 -> 45
static uint8_t de_bcd(uint8_t bcd)
{
    return (uint8_t)(((bcd >> 4) * 10U) + (bcd & 0x0FU));
}

//Pone la hora. Escribe los registros 0x00, 0x01 y 0x02 en una sola transferencia y, como
//el bit CH queda en 0, el reloj arranca aunque estuviera detenido.
HAL_StatusTypeDef ds1307_set_time(uint8_t h, uint8_t m, uint8_t s)
{
    uint8_t datos[3];      //segundos, minutos y horas, en BCD

    datos[0] = a_bcd(s);   //0x00: el bit 7 (CH) queda en 0, entonces el oscilador del RTC corre
    datos[1] = a_bcd(m);   //0x01
    datos[2] = a_bcd(h);   //0x02: el bit 6 queda en 0, formato de 24 horas
    return HAL_I2C_Mem_Write(&hi2c1, DS1307_ADDR, 0x00U, I2C_MEMADD_SIZE_8BIT, datos, 3U, DS1307_TIMEOUT);
}

//Lee la hora de los registros 0x00, 0x01 y 0x02. Si el DS1307 no responde, todo queda en 0.
HAL_StatusTypeDef ds1307_get_time(uint8_t *h, uint8_t *m, uint8_t *s)
{
    uint8_t datos[3] = {0};   //aquí llegan los 3 registros, en BCD
    HAL_StatusTypeDef estado = HAL_I2C_Mem_Read(&hi2c1, DS1307_ADDR, 0x00U, I2C_MEMADD_SIZE_8BIT,
                                                datos, 3U, DS1307_TIMEOUT);

    *s = de_bcd(datos[0] & 0x7FU);   //se quita el bit CH
    *m = de_bcd(datos[1]);
    *h = de_bcd(datos[2] & 0x3FU);   //se quitan los bits de formato 12/24 h
    return estado;
}

//Arranque del RTC: la hora y la fecha NO se escriben aquí, solo con los comandos settime y setdate.
//Se lee el registro 0x00 (segundos). Si el bit 7 (CH) está en 1 el oscilador estaba detenido
//(el módulo se quedó sin USB y sin una pila que lo alimente), y se escribe solo el registro
//0x00 con CH = 0 y los mismos segundos. Con CH en 0 no se escribe nada.
//El registro de control (0x07) no se toca.
bool ds1307_init(void)
{
    uint8_t segundos = 0U;   //el registro 0x00 tal como está en el RTC

    if (HAL_I2C_Mem_Read(&hi2c1, DS1307_ADDR, 0x00U, I2C_MEMADD_SIZE_8BIT,
                         &segundos, 1U, DS1307_TIMEOUT) != HAL_OK) {
        return false;                  //no responde, eso lo avisan los comandos time y date
    }
    if ((segundos & 0x80U) == 0U) {
        return false;                  //CH = 0: el reloj está corriendo, no se escribe nada
    }
    segundos &= 0x7FU;                 //CH = 0, conservando los segundos (bits 6 a 0)
    (void)HAL_I2C_Mem_Write(&hi2c1, DS1307_ADDR, 0x00U, I2C_MEMADD_SIZE_8BIT,
                            &segundos, 1U, DS1307_TIMEOUT);
    return true;
}

//Pone la fecha. Escribe los registros 0x04, 0x05 y 0x06 en una sola transferencia.
//El registro 0x03 (día de la semana) no se usa.
HAL_StatusTypeDef ds1307_set_date(uint8_t d, uint8_t mes, uint8_t a)
{
    uint8_t datos[3];        //día, mes y año, en BCD

    datos[0] = a_bcd(d);     //0x04
    datos[1] = a_bcd(mes);   //0x05
    datos[2] = a_bcd(a);     //0x06
    return HAL_I2C_Mem_Write(&hi2c1, DS1307_ADDR, 0x04U, I2C_MEMADD_SIZE_8BIT, datos, 3U, DS1307_TIMEOUT);
}

//Lee la fecha de los registros 0x04, 0x05 y 0x06. Si el DS1307 no responde, todo queda en 0.
HAL_StatusTypeDef ds1307_get_date(uint8_t *d, uint8_t *mes, uint8_t *a)
{
    uint8_t datos[3] = {0};   //aquí llegan los 3 registros, en BCD
    HAL_StatusTypeDef estado = HAL_I2C_Mem_Read(&hi2c1, DS1307_ADDR, 0x04U, I2C_MEMADD_SIZE_8BIT,
                                                datos, 3U, DS1307_TIMEOUT);

    *d   = de_bcd(datos[0]);
    *mes = de_bcd(datos[1]);
    *a   = de_bcd(datos[2]);
    return estado;
}
