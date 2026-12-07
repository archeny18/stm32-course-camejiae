//Aquí está el parser. Recibe una línea de texto, la parte en palabras y busca la primera
//palabra en una tabla para saber qué comando es, y las demás palabras quedan como argumentos.
//No toca nada de hardware, solo texto, por eso se podría probar en el PC con gcc.
//------------------------------------------------------------------------------------
//Hello world soy Cata

#include <string.h>        //Permite utilizar strcmp() para comparar palabras.
#include "cmd_parser.h"    //Los tipos cmd_t y cmd_id_t y el prototipo de cmd_parse().

//Cada fila de la tabla une una palabra escrita con su comando
typedef struct {
    const char *name;
    cmd_id_t    id;
} cmd_entry_t;

//La tabla de comandos. Si un comando no está aquí el parser no lo reconoce, aunque el resto del código exista
static const cmd_entry_t cmd_table[] = {
    { "help",     CMD_HELP     },
    { "mco",      CMD_MCO      },
    { "mcopre",   CMD_MCOPRE   },
    { "settime",  CMD_SETTIME  },
    { "time",     CMD_TIME     },
    { "setdate",  CMD_SETDATE  },
    { "date",     CMD_DATE     },
    { "captura",  CMD_CAPTURA  },
    { "datos",    CMD_DATOS    },
    { "acel",     CMD_ACEL     },
    { "color",    CMD_COLOR    },
    { "vel",      CMD_VEL      },
    { "pantalla", CMD_PANTALLA },
};

#define CMD_TABLE_LEN  (sizeof cmd_table / sizeof cmd_table[0])  //cuántas filas tiene la tabla, se calcula solo

static bool is_separator(char c);  //prototipo de la función que dice si un caracter separa palabras

//Parte la línea en palabras sin copiarla, cambiando cada separador por '\0'.
//La primera palabra se busca en cmd_table y las otras quedan como argumentos.
//Devuelve false si la línea está vacía.
bool cmd_parse(char *line, cmd_t *cmd)
{
    const char *words[CMD_MAX_ARGS + 1U];  //el nombre más los argumentos
    uint8_t word_count = 0U;               //cuántas palabras se han encontrado
    char *cursor = line;                   //recorre la línea caracter por caracter

    cmd->too_many_args = false;

    //1. Partir la línea en palabras, cada separador se vuelve '\0'
    while (*cursor != '\0') {
        if (is_separator(*cursor)) {
            *cursor = '\0';
            cursor++;
        } else if (word_count == (CMD_MAX_ARGS + 1U)) {
            cmd->too_many_args = true;     //ya no caben más palabras
            break;
        } else {
            words[word_count] = cursor;    //aquí empieza una palabra
            word_count++;
            while ((*cursor != '\0') && !is_separator(*cursor)) {
                cursor++;                  //avanzar hasta el final de la palabra
            }
        }
    }
    if (word_count == 0U) {
        return false;                          //la línea estaba vacía
    }

    //2. Buscar la primera palabra en la tabla
    cmd->name = words[0];
    cmd->id = CMD_UNKNOWN;
    for (size_t i = 0U; i < CMD_TABLE_LEN; i++) {
        if (strcmp(words[0], cmd_table[i].name) == 0) {   //strcmp devuelve 0 cuando las dos palabras son iguales
            cmd->id = cmd_table[i].id;
            break;
        }
    }

    //3. Las palabras que quedan son los argumentos
    cmd->argc = (uint8_t)(word_count - 1U);
    for (uint8_t i = 0U; i < cmd->argc; i++) {
        cmd->argv[i] = words[i + 1U];
    }
    return true;
}

//Devuelve true para los caracteres que separan palabras, que son el espacio, el tabulador y los fines de línea.
static bool is_separator(char c)
{
    return (c == ' ') || (c == '\t') || (c == '\r') || (c == '\n');
}
