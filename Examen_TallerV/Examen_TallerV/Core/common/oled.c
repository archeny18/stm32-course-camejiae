//Aquí está el driver mínimo del OLED SSD1306. Todo se dibuja primero en un buffer en RAM,
//donde cada byte es una columna de 8 pixeles de una página (el bit 0 es el pixel de arriba),
//y después oled_update() se lo manda a la pantalla por el I2C1.
//En el bus, después de la dirección va un byte de control: 0x00 si lo que sigue son comandos
//y 0x40 si son datos de pantalla. Por eso se usa HAL_I2C_Mem_Write() con ese byte de control
//en el lugar de la "dirección de memoria". El SSD1306 tiene 128 columnas por 64 filas y se
//usa así, sin rotar (ver oled_pixel).

//oled_update() no manda los 1024 bytes cada vez, porque a 100 kHz eso tarda ~92 ms y la
//pelotita quedaba en 10 cuadros por segundo. Se guarda una copia de lo que ya tiene el OLED y,
//en cada página, solo se manda el pedazo de columnas que cambió. Para la pelotita son ~15 ms.
//------------------------------------------------------------------------------------

#include <stdbool.h>  //Permite usar el tipo bool (true/false).
#include <string.h>   //Permite utilizar memset(), memcpy() y strchr().
#include "oled.h"     //Los prototipos de este módulo y el tamaño de la pantalla.
#include "i2c.h"      //Trae hi2c1, el bus donde está el OLED.

#define OLED_ADDR       (0x3CU << 1)   //dirección de 7 bits corrida un bit para la HAL
#define OLED_COMANDO    0x00U          //byte de control: vienen comandos
#define OLED_DATO       0x40U          //byte de control: vienen datos de pantalla
#define OLED_PAGINAS    (OLED_ALTO / 8U)   //la pantalla se divide en 8 páginas de 8 filas

static uint8_t oled_buf[OLED_ANCHO * OLED_ALTO / 8U];      //128 x 64 / 8 = 1024 bytes: lo que se dibuja
static uint8_t oled_enviado[OLED_ANCHO * OLED_ALTO / 8U];  //copia de lo que ya se le mandó al OLED
static bool oled_todo = true;          //true: mandar la pantalla completa (al arrancar o si falló un envío)

//Fuente de 5x7 solo con los caracteres que se usan en las tres pantallas.
//Cada caracter son 5 columnas; el bit 0 de cada columna es la fila de arriba.
static const char font_chars[] = " -0123456789:/ABCDEFGHILMNOPRSTUXY";   //los caracteres, en el mismo orden que font
static const uint8_t font[][5] = {                                       //el dibujo de cada caracter
    {0x00, 0x00, 0x00, 0x00, 0x00},  // ' '
    {0x08, 0x08, 0x08, 0x08, 0x08},  // '-'
    {0x3E, 0x51, 0x49, 0x45, 0x3E},  // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00},  // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46},  // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31},  // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10},  // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39},  // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30},  // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03},  // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36},  // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E},  // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00},  // ':'
    {0x20, 0x10, 0x08, 0x04, 0x02},  // '/'
    {0x7E, 0x11, 0x11, 0x11, 0x7E},  // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36},  // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22},  // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C},  // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41},  // 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01},  // 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A},  // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F},  // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00},  // 'I'
    {0x7F, 0x40, 0x40, 0x40, 0x40},  // 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F},  // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06},  // 'P'
    {0x7F, 0x09, 0x19, 0x29, 0x46},  // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31},  // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01},  // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F},  // 'U'
    {0x63, 0x14, 0x08, 0x14, 0x63},  // 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07},  // 'Y'
};

//Secuencia de arranque. Lo que no aparece queda con el valor de reset, que ya sirve para 128 x 64.
static uint8_t oled_init_cmds[] = {   //sin const, porque HAL_I2C_Mem_Write() pide un puntero que no sea const
    0xAE,         //display apagado
    0x20, 0x00,   //modo de direccionamiento horizontal: al final de una página sigue la siguiente
    0x8D, 0x14,   //charge pump encendida (el módulo genera el voltaje del panel)
    0xA1,         //remapeo de segmentos: la columna 0 queda a la izquierda vista con los pines arriba (0xA0 la espeja)
    0xC8,         //barrido de COM invertido: la fila 0 queda arriba vista con los pines arriba (0xC0 la voltea)
    0xAF,         //display encendido
};

//Arranca el OLED: espera a que se energice, le manda la secuencia de arranque y deja la
//pantalla en negro. El I2C1 ya tiene que estar configurado (i2c1_init()).
void oled_init(void)
{
    HAL_Delay(100U);   //dar tiempo a que el OLED arranque después de energizar
    (void)HAL_I2C_Mem_Write(&hi2c1, OLED_ADDR, OLED_COMANDO, I2C_MEMADD_SIZE_8BIT,
                            oled_init_cmds, sizeof oled_init_cmds, 100U);   //si no responde no pasa nada, oled_update() lo reintenta
    oled_clear();
    oled_update();     //como oled_todo arranca en true, la primera vez se manda la pantalla completa
}

//Borra el buffer (todos los pixeles apagados). La pantalla no cambia hasta oled_update().
void oled_clear(void)
{
    memset(oled_buf, 0, sizeof oled_buf);
}

//Prende el pixel (x, y) sin ninguna rotación: x es la columna del SSD1306 (0 a 127) e y su
//fila (0 a 63). La fila y está en la página y / 8, en el bit y % 8 del byte de la columna x.
void oled_pixel(uint32_t x, uint32_t y)
{
    if ((x < OLED_ANCHO) && (y < OLED_ALTO)) {
        oled_buf[x + ((y / 8U) * OLED_ANCHO)] |= (uint8_t)(1U << (y % 8U));
    }
}

//Escribe un texto empezando en la columna x de una fila de texto (0 a 7). Dibuja cada letra
//pixel por pixel con oled_pixel(), y un caracter que no está en la fuente sale en blanco.
//Si el texto no cabe, lo que se sale por la derecha se corta.
void oled_text(uint32_t x, uint32_t fila, const char *texto)
{
    while ((*texto != '\0') && ((x + 5U) <= OLED_ANCHO)) {
        const char *p = strchr(font_chars, *texto);                       //busca el caracter en la fuente
        uint32_t letra = (p != NULL) ? (uint32_t)(p - font_chars) : 0U;   //su posición, o 0 (espacio) si no está

        for (uint32_t col = 0U; col < 5U; col++) {
            for (uint32_t bit = 0U; bit < 7U; bit++) {
                if ((font[letra][col] & (1U << bit)) != 0U) {   //si ese bit está en 1, el pixel va prendido
                    oled_pixel(x + col, (fila * 8U) + bit);
                }
            }
        }
        x += 6U;     //5 columnas de la letra + 1 de espacio
        texto++;
    }
}

//Manda al OLED solo lo que cambió. En cada página busca la primera y la última columna que
//son distintas de lo que ya se mandó, abre una ventana de escritura solo en ese pedazo
//(0x21 columna inicial y final, 0x22 página inicial y final) y manda esos bytes.
//Una página que no cambió no se manda. La pantalla completa (1024 bytes) tarda unos 95 ms.
void oled_update(void)
{
    for (uint32_t pag = 0U; pag < OLED_PAGINAS; pag++) {
        const uint8_t *nuevo = &oled_buf[pag * OLED_ANCHO];    //la página como quedó dibujada
        uint8_t *viejo = &oled_enviado[pag * OLED_ANCHO];      //la página como la tiene el OLED
        uint32_t ini = 0U;                                     //primera columna por mandar
        uint32_t fin = OLED_ANCHO - 1U;                        //última columna por mandar

        //1. Buscar el pedazo que cambió (si hay que mandar todo, queda la página completa)
        if (!oled_todo) {
            while ((ini < OLED_ANCHO) && (nuevo[ini] == viejo[ini])) {
                ini++;
            }
            if (ini == OLED_ANCHO) {
                continue;                  //esta página quedó igual
            }
            while (nuevo[fin] == viejo[fin]) {
                fin--;
            }
        }

        //2. Abrir la ventana de escritura en ese pedazo y mandar sus bytes
        uint8_t ventana[6] = {0x21U, (uint8_t)ini, (uint8_t)fin, 0x22U, (uint8_t)pag, (uint8_t)pag};
        uint16_t n = (uint16_t)(fin - ini + 1U);                //cuántos bytes se mandan

        if ((HAL_I2C_Mem_Write(&hi2c1, OLED_ADDR, OLED_COMANDO, I2C_MEMADD_SIZE_8BIT,
                               ventana, sizeof ventana, 100U) != HAL_OK) ||
            (HAL_I2C_Mem_Write(&hi2c1, OLED_ADDR, OLED_DATO, I2C_MEMADD_SIZE_8BIT,
                               (uint8_t *)nuevo + ini, n, 100U) != HAL_OK)) {
            oled_todo = true;              //no se sabe qué quedó en el OLED: la próxima vez se manda todo
            return;
        }
        memcpy(&viejo[ini], &nuevo[ini], n);   //3. Anotar que el OLED ya tiene ese pedazo
    }
    oled_todo = false;                         //todo salió bien, la próxima vez se manda solo lo que cambie
}
