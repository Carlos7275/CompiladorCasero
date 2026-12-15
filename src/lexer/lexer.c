#include "lexer.h"
#include "types.h"
#include "errors.h"
#include <ctype.h>
#include <string.h>
#include <stdlib.h>

const char palabReserv[][100] = {"Leer", "Mostrar", "Mientras", "Continuar", "Romper", "Para", "Si", "Sino", "Encambio", "Cadena", "Entero", "Flotante", "Caracter", "Booleano", "Paso", "Verdadero", "Falso", "Constante", "Void", "void", "Retornar", "Importar", "Intentar", "Capturar", "Lanzar", "Clase", "Hereda", "Publico", "Protegido", "Privado", "Virtual", "Sobrescribe", "Nuevo", "Constructor", "Destructor", "Destruir"};

/**
 * Reconoce un identificador o palabra reservada.
 *
 * @param archivo Flujo de entrada.
 * @param car_inicial Primer carácter del identificador.
 * @param Col Columna inicial.
 * @param Renglon Número de línea.
 */
void EsID(FILE *archivo, char car_inicial, int Col, int Renglon)
{
    char lexema[100];
    size_t i = 0;
    lexema[i++] = car_inicial;

    int car_siguiente;

    while ((car_siguiente = fgetc(archivo)) != EOF && i < sizeof(lexema) - 1)
    {
        if (isalnum(car_siguiente) || car_siguiente == '_')
        {
            lexema[i++] = car_siguiente;
        }
        else
        {
            ungetc(car_siguiente, archivo);
            break;
        }
    }
    lexema[i] = '\0';

    enum TipoToken token_type = ID;
    enum TipoDato data_type = OTRO;

    data_type = EsPalabraReservadaConTipo(lexema, &token_type);
    generarToken(token_type, lexema, data_type, Col, Renglon);
}

/**
 * Reconoce una cadena literal delimitada por comillas dobles.
 *
 * @param archivo Flujo de entrada.
 * @param car Primer carácter de la cadena.
 * @param Col Columna inicial.
 * @param Renglon Número de línea.
 */
void EsCadena(FILE *archivo, char car, int Col, int Renglon)
{
    char lexema[1000];
    int i = 0;

    lexema[i++] = car;

    int FlagError = 1;

    while ((car = fgetc(archivo)) != EOF && i < (int)(sizeof(lexema) - 1))
    {
        if (isascii(car) && car != '"')
        {
            lexema[i++] = car;
        }
        else if (car == '"')
        {
            lexema[i++] = '"';
            FlagError = 0;
            break;
        }
    }

    lexema[i] = '\0';

    if (FlagError == 0)
    {
        generarToken(CAD, lexema, STRING, Col, Renglon);
    }
    else
    {
        if (diagnostics_json_enabled())
        {
            report_diagnostic("MX1001", "error", "lexer", Renglon, Col,
                              "La cadena de texto no tiene comilla de cierre.");
            emit_diagnostics_json();
        }
        else
            printf("Error en la cadena: falta cerrar la comilla doble (\")\n");
        exit(1);
    }
}

/**
 * Reconoce un literal numérico entero o flotante.
 *
 * @param arch Flujo de entrada.
 * @param car_inicial Primer dígito del número.
 * @param Col Columna inicial.
 * @param Renglon Número de línea.
 */
void EsNum(FILE *arch, char car_inicial, int Col, int Renglon)
{
    char lexema[100] = {0};
    int i = 0;
    int cantPuntos = 0;

    lexema[i++] = car_inicial;

    char next_char;

    while (i < (int)(sizeof(lexema) - 1))
    {
        next_char = fgetc(arch); // Usar fgetc o tu readNextChar() aquí
        if (next_char == EOF)
        {
            break; // Fin de archivo, salir
        }

        if (isdigit(next_char))
        {
            lexema[i++] = next_char;
        }
        else if (next_char == '.' && cantPuntos == 0)
        {
            lexema[i++] = next_char;
            cantPuntos++;
        }
        else if (next_char == '.' && cantPuntos == 1)
        {
            if (diagnostics_json_enabled())
            {
                report_diagnostic("MX1002", "error", "lexer", Renglon,
                                  Col + (int)strlen(lexema),
                                  "El numero tiene mas de un punto decimal.");
                emit_diagnostics_json();
            }
            else
                fprintf(stderr, "Error (R%d, C%d): un número no puede tener más de un punto decimal\n", Renglon, Col);
            exit(EXIT_FAILURE);
        }
        // Caracteres que DEBEN terminar el número pero NO son parte de él
        else if (isspace(next_char) || next_char == ';' ||
                 next_char == '+' || next_char == '-' ||
                 next_char == '*' || next_char == '/' || next_char == '%' ||
                 next_char == '=' || next_char == '<' || next_char == '>' ||
                 next_char == '!' || next_char == '&' || next_char == '|' ||
                 next_char == '(' || next_char == ')' ||
                 next_char == '[' || next_char == ']' ||
                 next_char == '{' || next_char == '}' ||
                 next_char == ',' || next_char == ':' || next_char == '.')
        {
            ungetc(next_char, arch); // Devolver el carácter al flujo
            break;                   // Terminar el procesamiento del número
        }
        else
        {
            if (diagnostics_json_enabled())
            {
                report_diagnosticf("MX1003", "error", "lexer", Renglon,
                                   Col + (int)strlen(lexema),
                                   "El caracter '%c' no es valido dentro de un numero.", next_char);
                emit_diagnostics_json();
            }
            else
                fprintf(stderr, "Error (R%d, C%d): carácter inválido '%c' en número\n", Renglon, Col, next_char);
            exit(EXIT_FAILURE);
        }
    }

    lexema[i] = '\0';

    int tipoDato = (cantPuntos == 0) ? INT : FLOAT;
    generarToken(NUM, lexema, tipoDato, Col, Renglon);
}

enum TipoDato EsPalabraReservadaConTipo(const char *lexema, enum TipoToken *out_tipo_token)
{
    const int longitud = sizeof(palabReserv) / sizeof(palabReserv[0]);
    for (int i = 0; i < longitud; i++)
    {
        if (strcmp(lexema, palabReserv[i]) == 0)
        {
            *out_tipo_token = PalRes;

            if (strcmp(lexema, "Entero") == 0)
                return INT;
            if (strcmp(lexema, "Cadena") == 0)
                return STRING;
            if (strcmp(lexema, "Caracter") == 0)
                return CHAR;
            if (strcmp(lexema, "Flotante") == 0)
                return FLOAT;
            if (strcmp(lexema, "Verdadero") == 0 || strcmp(lexema, "Falso") == 0)
            {

                return BOOL;
            }
            if (strcmp(lexema, "Void") == 0 || strcmp(lexema, "void") == 0)
                return TIPO_VOID;

            return TIPO_VOID;
        }
    }
    return OTRO;
}

/**
 * Reconoce operadores y símbolos especiales del lenguaje.
 *
 * @param archivo Flujo de entrada.
 * @param car_inicial Símbolo actual.
 * @param Col Columna inicial.
 * @param Renglon Número de línea.
 */
void EsSimbolo(FILE *archivo, char car_inicial, int Col, int Renglon)
{
    char lexema[4] = {0};
    int next_char_val;

    lexema[0] = car_inicial;

    switch (car_inicial)
    {
    case '+':
        next_char_val = fgetc(archivo);

        if (next_char_val == '+')
        {
            lexema[1] = '+';
            generarToken(UNARIO, lexema, OTRO, Col, Renglon);
        }
        else if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);

            generarToken(OPAR, lexema, OTRO, Col, Renglon);
        }
        break;

    case '-':
        next_char_val = fgetc(archivo);

        if (next_char_val == '-')
        {
            lexema[1] = '-';
            generarToken(UNARIO, lexema, OTRO, Col, Renglon);
        }
        else if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);

            generarToken(OPAR, lexema, OTRO, Col, Renglon);
        }
        break;

    case '*':
    case '/':
    case '%':
        next_char_val = fgetc(archivo);

        if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);

            generarToken(OPAR, lexema, OTRO, Col, Renglon);
        }
        break;

    case '=':
        next_char_val = fgetc(archivo);

        if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPCOMP, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);

            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        break;

    case '!':
        next_char_val = fgetc(archivo);

        if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPCOMP, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);

            generarToken(OPLOG, lexema, OTRO, Col, Renglon);
        }
        break;

    case '<':
    case '>':
        next_char_val = fgetc(archivo);

        if (next_char_val == car_inicial)
        {
            lexema[1] = (char)next_char_val;
            int after_shift = fgetc(archivo);
            if (after_shift == '=')
            {
                lexema[2] = '=';
                generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
            }
            else
            {
                if (after_shift != EOF)
                    ungetc(after_shift, archivo);
                generarToken(OPAR, lexema, OTRO, Col, Renglon);
            }
        }
        else if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPCOMP, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);

            generarToken(OPCOMP, lexema, OTRO, Col, Renglon);
        }
        break;

    case '&':
        next_char_val = fgetc(archivo);

        if (next_char_val == '&')
        {
            lexema[1] = '&';
            generarToken(OPLOG, lexema, OTRO, Col, Renglon);
        }
        else if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);
            generarToken(OPAR, lexema, OTRO, Col, Renglon);
        }
        break;

    case '|':
        next_char_val = fgetc(archivo);

        if (next_char_val == '|')
        {
            lexema[1] = '|';
            generarToken(OPLOG, lexema, OTRO, Col, Renglon);
        }
        else if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);
            generarToken(OPAR, lexema, OTRO, Col, Renglon);
        }
        break;

    case '^':
        next_char_val = fgetc(archivo);
        if (next_char_val == '=')
        {
            lexema[1] = '=';
            generarToken(OPASIGN, lexema, OTRO, Col, Renglon);
        }
        else
        {
            if (next_char_val != EOF)
                ungetc(next_char_val, archivo);
            generarToken(OPAR, lexema, OTRO, Col, Renglon);
        }
        break;
    case '~':
        generarToken(OPAR, lexema, OTRO, Col, Renglon);
        break;

    case '[':
    case ']':
    case '{':
    case '}':
    case '(':
    case ')':
    case ';':
    case ':':
    case ',':
    case '.':
    case '?':
        generarToken(ESPECIAL, lexema, OTRO, Col, Renglon);
        break;

    case '"':
        if (diagnostics_json_enabled())
        {
            report_diagnostic("MX1005", "error", "lexer", Renglon, Col,
                              "Se encontro una comilla doble inesperada.");
            emit_diagnostics_json();
        }
        else
            fprintf(stderr,
                    "Error (R%d, C%d): Comilla doble inesperada aquí.\n",
                    Renglon, Col);
        exit(EXIT_FAILURE);
        break;

    default:
        generarToken(DESCONOCIDO, lexema, OTRO, Col, Renglon);
        break;
    }
}
