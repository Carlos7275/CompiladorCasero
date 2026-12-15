#ifndef CODEGEN_H
#define CODEGEN_H

#include <stdio.h>
#include "parser.h"
#include "symbols.h"

#define INITIAL_IR_CAPACITY 128

typedef enum
{
    IR_ADD,
    IR_SUB,
    IR_MUL,
    IR_DIV,
    IR_MOD,
    IR_BIT_AND,
    IR_BIT_OR,
    IR_BIT_XOR,
    IR_SHIFT_LEFT,
    IR_SHIFT_RIGHT,
    IR_BIT_NOT,
    IR_NEG,
    IR_LT,
    IR_GT,
    IR_LE,
    IR_GE,
    IR_EQ,
    IR_NE,
    IR_AND,
    IR_OR,
    IR_NOT,
    IR_ASSIGN,
    IR_LABEL,
    IR_GOTO,
    IR_IF_FALSE_GOTO,

    IR_LOAD_ARRAY,
    IR_STORE_ARRAY,
    IR_ALLOC_OBJECT,
    IR_LOAD_FIELD,
    IR_STORE_FIELD,
    IR_IF_OBJECT_TYPE_GOTO,

    IR_PRINT,
    IR_READ,
    IR_NATIVE_CALL,

    /* Llamadas y funciones reales del backend. */
    IR_CALL,
    IR_FUNCTION_BEGIN,
    IR_FUNCTION_END,
    IR_HALT,
    IR_DEBUG_STEP,
    IR_THROW,
    IR_DIV_ZERO_CHECK
} IROperation;

typedef struct
{
    IROperation op;
    char *arg1;
    char *arg2;
    char *result;
} Quadruple;

void init_ir_generator(void);
void set_interactive_debugger(int enabled);
/**
 * @brief Inicia el proceso de generación de código intermedio.
 *
 * Esta función es el punto de entrada para la fase de CodeGen.
 * Recorre el Árbol de Sintaxis Abstracta (AST) y produce una secuencia de cuádruplos.
 *
 * @param root_ast_node Un puntero al nodo raíz del AST (típicamente AST_PROGRAMA).
 * @param global_sym_table Un puntero a la tabla de símbolos global, que permite
 * consultar información sobre variables y constantes.
 */
void generar_codigo_intermedio(ASTNode *root_ast_node, TablaSimbolos *global_sym_table);

/**
 * @brief Emite un cuádruplo y lo añade a la secuencia de código intermedio.
 *
 * Esta función es la interfaz principal para añadir instrucciones al IR.
 *
 * @param op La operación del cuádruplo (ej., IR_ADD, IR_ASSIGN).
 * @param arg1 El primer argumento (nombre de variable, literal, temporal, etc.). Puede ser NULL.
 * @param arg2 El segundo argumento. Puede ser NULL.
 * @param result El resultado de la operación (donde se almacena). Puede ser NULL.
 */
void emit_quad(IROperation op, const char *arg1, const char *arg2, const char *result);

/**
 * @brief Genera y devuelve un nuevo nombre temporal único (ej., "t0", "t1").
 *
 * Cada llamada a esta función garantiza un nombre diferente para un temporal.
 * La memoria para el nombre debe ser liberada por el llamador.
 *
 * @return Un puntero a una cadena de caracteres que representa el nuevo temporal.
 */
char *new_temp(void);

/**
 * @brief Genera y devuelve un nuevo nombre de etiqueta único (ej., "L0", "L1").
 *
 * Útil para la generación de saltos condicionales e incondicionales.
 * La memoria para el nombre debe ser liberada por el llamador.
 *
 * @return Un puntero a una cadena de caracteres que representa la nueva etiqueta.
 */
char *new_label(void);

/**
 * @brief Devuelve un puntero al arreglo global de cuádruplos generados.
 * @return Un puntero al inicio del arreglo de Quadruple.
 */
Quadruple *get_ir_code(void);

/**
 * @brief Devuelve el número total de cuádruplos generados hasta el momento.
 * @return El número de cuádruplos.
 */
int get_ir_code_size(void);

/**
 * @brief Imprime el código intermedio generado a la salida estándar.
 */
void imprimir_codigo_intermedio(void);

/**
 * @brief Optimiza el CodigoIntermedio de todas sus operaciones.
 */
void optimize_ir_code(void);

/**
 * @brief Genera el código ensamblador x86-64 a partir del código intermedio.
 *
 * El backend soporta llamadas reales a funciones mediante IR_CALL y permite
 * mantener un stack frame independiente por invocación, incluyendo recursión.
 *
 * @param f Archivo de salida donde se escribirá el ensamblador generado.
 */
void generate_asm(FILE *f);

/**
 * @brief Convierte un nombre a una representación segura para usarlo como símbolo ASM.
 * @param nombre Nombre original del símbolo.
 * @return Nombre seguro para el ensamblador.
 */
const char *nombre_asm_seguro(const char *nombre);

char *resolver_operando_cadena(const char *s);
#endif
