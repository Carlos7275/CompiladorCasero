#include "parser.h"
#include <errno.h>
#include <stdint.h>
#include <limits.h>
#include "types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "errors.h"

extern struct nodo *raiz;

struct nodo *token_actual_parser;
static struct nodo *ultimo_token_consumido;
static ASTNode *parseExpresionBitwiseOR(void);

static int parser_fprintf(FILE *stream, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    if (stream == stderr && diagnostics_json_enabled())
    {
        char message[512];
        vsnprintf(message, sizeof(message), fmt, args);
        va_end(args);
        message[strcspn(message, "\r\n")] = '\0';
        struct Token *token = peekToken();
        int line = token ? token->Renglon :
                   (ultimo_token_consumido
                        ? ultimo_token_consumido->info.Renglon : 1);
        int column = token ? token->Columna :
                     (ultimo_token_consumido
                          ? ultimo_token_consumido->info.Columna +
                                (int)strlen(ultimo_token_consumido->info.Lexema)
                          : 0);
        report_diagnostic("MX2001", "error", "parser", line, column, message);
        emit_diagnostics_json();
        return 0;
    }
    int result = vfprintf(stream, fmt, args);
    va_end(args);
    return result;
}

#define fprintf parser_fprintf

/**
 * Inicializa el parser apuntando al primer token del flujo de entrada.
 */
void iniciarParser(void)
{
    token_actual_parser = raiz;
    ultimo_token_consumido = NULL;
}

/**
 * Devuelve el token actual sin consumirlo.
 *
 * @return Token visible actual o NULL si no hay más elementos.
 */
struct Token *peekToken(void)
{
    if (token_actual_parser != NULL)
    {
        return &(token_actual_parser->info);
    }
    return NULL;
}

/**
 * Consume y devuelve el token actual del flujo del parser.
 *
 * @return Token consumido o NULL si no existe.
 */
struct Token *consumirToken(void)
{
    if (token_actual_parser != NULL)
    {
        ultimo_token_consumido = token_actual_parser;
        struct Token *token_consumido = &(token_actual_parser->info);

        token_actual_parser = token_actual_parser->der;
        return token_consumido;
    }
    return NULL;
}

/**
 * Verifica que el siguiente token coincida con el esperado.
 *
 * @param tipo_esperado Tipo de token esperado.
 * @param lexema_esperado Lexema esperado, o NULL si no se valida texto.
 */
void match(enum TipoToken tipo_esperado, const char *lexema_esperado)
{
    struct Token *actual_token = peekToken();

    if (actual_token == NULL)
    {
        struct nodo *previous = ultimo_token_consumido;
        int line = previous ? previous->info.Renglon : 1;
        int column = previous
                         ? previous->info.Columna +
                               (int)strlen(previous->info.Lexema)
                         : 0;
        if (diagnostics_json_enabled())
        {
            report_diagnosticf("MX2001", "error", "parser", line, column,
                               "El archivo termino antes de completar la instruccion; se esperaba %s.",
                               lexema_esperado ? lexema_esperado : "otro elemento");
            emit_diagnostics_json();
            exit(EXIT_FAILURE);
        }
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba TipoToken %d ('%s'), pero se encontró el fin del archivo (EOF) inesperadamente.\n",
                line, column,
                tipo_esperado, lexema_esperado ? lexema_esperado : "Cualquier Lexema");
        exit(EXIT_FAILURE);
    }

    if (actual_token->TipoToken != tipo_esperado)
    {
        if (diagnostics_json_enabled())
        {
            report_diagnosticf("MX2001", "error", "parser",
                               actual_token->Renglon, actual_token->Columna,
                               "Token inesperado '%s'.", actual_token->Lexema);
            emit_diagnostics_json();
            exit(EXIT_FAILURE);
        }
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba TipoToken %d, se encontró TipoToken %d (Lexema: '%s').\n",
                actual_token->Renglon, actual_token->Columna,
                tipo_esperado, actual_token->TipoToken, actual_token->Lexema);
        exit(EXIT_FAILURE);
    }

    if (lexema_esperado != NULL && strcmp(actual_token->Lexema, lexema_esperado) != 0)
    {
        if (diagnostics_json_enabled())
        {
            report_diagnosticf("MX2001", "error", "parser",
                               actual_token->Renglon, actual_token->Columna,
                               "Se esperaba '%s', pero se encontro '%s'.",
                               lexema_esperado, actual_token->Lexema);
            emit_diagnostics_json();
            exit(EXIT_FAILURE);
        }
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba el lexema '%s', se encontró '%s'.\n",
                actual_token->Renglon, actual_token->Columna, lexema_esperado, actual_token->Lexema);
        exit(EXIT_FAILURE);
    }

    consumirToken();
}

/**
 * Crea un nodo del árbol sintáctico con valores inicializados por defecto.
 *
 * @param type Tipo del nodo.
 * @param renglon Línea donde aparece el nodo.
 * @param columna Columna donde aparece el nodo.
 * @return Nuevo nodo creado.
 */
ASTNode *crearNodoAST(enum ASTNodeType type, int renglon, int columna)
{
    ASTNode *newNode = (ASTNode *)malloc(sizeof(ASTNode));

    if (newNode == NULL)
    {
        perror("Error de asignación de memoria para nodo AST");
        exit(EXIT_FAILURE);
    }

    newNode->type = type;
    newNode->renglon = renglon;
    newNode->columna = columna;

    newNode->hijo_izq = NULL;
    newNode->hijo_der = NULL;
    newNode->siguiente_hermano = NULL;

    newNode->valor.nombre_id = NULL;
    newNode->valor.valor_numero = 0.0;
    newNode->valor.valor_cadena = NULL;
    newNode->valor.valor_booleano = 0;
    newNode->tipoconstante = -1;
    newNode->declared_type_info = -1;
    newNode->ir_result_name = NULL;
    newNode->parametros = NULL;
    newNode->symbol_scope = NULL;
    newNode->return_type = TIPO_ERROR;
    newNode->tipo_nombre = NULL;
    newNode->acceso_miembro = ACCESO_PUBLICO;
    newNode->es_virtual = 0;
    newNode->es_override = 0;
    newNode->es_clase = 0;
    newNode->receptor_nombre = NULL;

    return newNode;
}

/**
 * Libera recursivamente la memoria del árbol sintáctico.
 *
 * @param node Raíz del árbol a liberar.
 */
void liberar_ast(ASTNode *node)
{
    if (node == NULL)
        return;

    ASTNode *hermano = node->siguiente_hermano;
    node->siguiente_hermano = NULL;

    liberar_ast(node->hijo_izq);
    node->hijo_izq = NULL;

    liberar_ast(node->hijo_der);
    node->hijo_der = NULL;

    liberar_ast(node->parametros);
    node->parametros = NULL;

    switch (node->type)
    {
    case AST_IDENTIFICADOR:
        free(node->valor.nombre_id);
        node->valor.nombre_id = NULL;
        break;

    case AST_LITERAL_CADENA:
    case AST_IMPORT:
        free(node->valor.valor_cadena);
        node->valor.valor_cadena = NULL;
        break;

    default:
        break;
    }

    free(node->tipo_nombre);
    node->tipo_nombre = NULL;

    free(node->receptor_nombre);
    node->receptor_nombre = NULL;

    free(node->ir_result_name);
    node->ir_result_name = NULL;

    free(node);

    liberar_ast(hermano);
}

/**
 * Construye el nodo principal del programa a partir de la lista de sentencias.
 *
 * @return Nodo raíz del programa.
 */
ASTNode *parsePrograma(void)
{
    iniciarParser();
    ASTNode *programa_node = crearNodoAST(AST_PROGRAMA, 1, 1);
    programa_node->hijo_izq = parseListaSentencias();
    return programa_node;
}

/**
 * Parsea la secuencia de sentencias y declaraciones del programa.
 *
 * @return Lista enlazada de nodos que representan sentencias.
 */
ASTNode *parseListaSentencias(void)
{
    ASTNode *head = NULL;
    ASTNode *tail = NULL;

    while (peekToken() != NULL)
    {
        struct Token *current_token = peekToken();

        if (current_token->TipoToken == PalRes &&
            strcmp(current_token->Lexema, "Sino") == 0)
        {
            break;
        }

        if (current_token->TipoToken == ESPECIAL && strcmp(current_token->Lexema, "}") == 0)
        {
            break;
        }

        ASTNode *current_stmt = parseSentenciaODeclaracion();
        if (current_stmt == NULL)
        {

            break;
        }
        if (head == NULL)
        {
            head = current_stmt;
        }
        else
        {
            tail->siguiente_hermano = current_stmt;
        }
        tail = current_stmt;
        while (tail->siguiente_hermano != NULL)
            tail = tail->siguiente_hermano;
    }
    return head;
}

/**
 * Detecta y parsea una sentencia o declaración del lenguaje.
 *
 * @return Nodo sintáctico asociado a la sentencia detectada.
 */
ASTNode *parseSentenciaODeclaracion(void)
{
    ASTNode *node = NULL;
    struct Token *token_inicio_sentencia = peekToken();

    if (token_inicio_sentencia == NULL)
    {
        return NULL;
    }

    struct nodo *dot_token = token_actual_parser ? token_actual_parser->der : NULL;
    if (token_inicio_sentencia->TipoToken == ID && dot_token &&
        strcmp(dot_token->info.Lexema, ".") == 0 && dot_token->der &&
        dot_token->der->der &&
        strcmp(dot_token->der->der->info.Lexema, "(") == 0)
    {
        node = parseFactor();
        match(ESPECIAL, ";");
        return node;
    }

    if (token_inicio_sentencia->TipoToken == PalRes &&
        strcmp(token_inicio_sentencia->Lexema, "Clase") == 0)
    {
        struct Token *class_token = consumirToken();
        struct Token *name_token = peekToken();
        if (!name_token || name_token->TipoToken != ID)
        {
            fprintf(stderr, "Error de sintaxis en (R%d, C%d): se esperaba el nombre de la clase.\n",
                    class_token->Renglon, class_token->Columna);
            exit(EXIT_FAILURE);
        }
        consumirToken();

        ASTNode *class_node = crearNodoAST(AST_DECLARACION_TIPO,
                                           class_token->Renglon,
                                           class_token->Columna);
        class_node->es_clase = 1;
        class_node->hijo_izq = crearNodoAST(AST_IDENTIFICADOR,
                                            name_token->Renglon,
                                            name_token->Columna);
        class_node->hijo_izq->valor.nombre_id = strdup(name_token->Lexema);

        if (peekToken() && peekToken()->TipoToken == PalRes &&
            strcmp(peekToken()->Lexema, "Hereda") == 0)
        {
            consumirToken();
            struct Token *parent_token = peekToken();
            if (!parent_token || parent_token->TipoToken != ID)
            {
                fprintf(stderr, "Error de sintaxis en (R%d, C%d): se esperaba el nombre de la clase base.\n",
                        parent_token ? parent_token->Renglon : class_token->Renglon,
                        parent_token ? parent_token->Columna : class_token->Columna);
                exit(EXIT_FAILURE);
            }
            consumirToken();
            class_node->tipo_nombre = strdup(parent_token->Lexema);
        }

        match(ESPECIAL, "{");
        ASTNode *field_tail = NULL;
        ASTNode *method_tail = NULL;
        while (peekToken() && strcmp(peekToken()->Lexema, "}") != 0)
        {
            enum AccesoMiembro access = ACCESO_PRIVADO;
            int is_virtual = 0;
            int is_override = 0;
            int reading_modifiers = 1;
            while (peekToken() && reading_modifiers)
            {
                const char *modifier = peekToken()->Lexema;
                if (strcmp(modifier, "Publico") == 0)
                    access = ACCESO_PUBLICO;
                else if (strcmp(modifier, "Protegido") == 0)
                    access = ACCESO_PROTEGIDO;
                else if (strcmp(modifier, "Privado") == 0)
                    access = ACCESO_PRIVADO;
                else if (strcmp(modifier, "Virtual") == 0)
                    is_virtual = 1;
                else if (strcmp(modifier, "Sobrescribe") == 0)
                    is_override = 1;
                else
                    reading_modifiers = 0;
                if (reading_modifiers)
                    consumirToken();
            }

            ASTNode *member = NULL;
            struct Token *special_method = peekToken();
            if (special_method && special_method->TipoToken == PalRes &&
                (strcmp(special_method->Lexema, "Constructor") == 0 ||
                 strcmp(special_method->Lexema, "Destructor") == 0))
            {
                int is_constructor = strcmp(special_method->Lexema, "Constructor") == 0;
                consumirToken();
                member = crearNodoAST(AST_FUNCION, special_method->Renglon,
                                      special_method->Columna);
                member->hijo_izq = crearNodoAST(AST_IDENTIFICADOR,
                                                special_method->Renglon,
                                                special_method->Columna);
                member->hijo_izq->valor.nombre_id = strdup(
                    is_constructor ? "__constructor" : "__destructor");
                member->return_type = TIPO_VOID;
                match(ESPECIAL, "(");
                ASTNode *parameter_head = NULL;
                ASTNode *parameter_tail = NULL;
                while (is_constructor && peekToken() &&
                       strcmp(peekToken()->Lexema, ")") != 0)
                {
                    struct Token *type_token = consumirToken();
                    struct Token *name_token = peekToken();
                    if (!type_token || !name_token || name_token->TipoToken != ID)
                    {
                        fprintf(stderr,
                                "Parametro invalido en (R%d, C%d): se esperaba <Tipo> <Identificador>.\n",
                                type_token ? type_token->Renglon : special_method->Renglon,
                                type_token ? type_token->Columna : special_method->Columna);
                        exit(EXIT_FAILURE);
                    }
                    consumirToken();
                    ASTNode *parameter = crearNodoAST(AST_DECLARACION_VAR,
                                                      type_token->Renglon,
                                                      type_token->Columna);
                    parameter->declared_type_info = type_token->tipoDato;
                    parameter->hijo_izq = crearNodoAST(AST_IDENTIFICADOR,
                                                       name_token->Renglon,
                                                       name_token->Columna);
                    parameter->hijo_izq->valor.nombre_id = strdup(name_token->Lexema);
                    if (!parameter_head)
                        parameter_head = parameter;
                    else
                        parameter_tail->siguiente_hermano = parameter;
                    parameter_tail = parameter;
                    if (peekToken() && strcmp(peekToken()->Lexema, ",") == 0)
                        consumirToken();
                    else
                        break;
                }
                member->parametros = parameter_head;
                match(ESPECIAL, ")");
                match(ESPECIAL, "{");
                member->hijo_der = parseBloqueSentencias();
                match(ESPECIAL, "}");
            }
            else
            {
                member = parseSentenciaODeclaracion();
            }
            if (!member)
                continue;
            member->acceso_miembro = access;
            member->es_virtual = is_virtual;
            member->es_override = is_override;

            ASTNode **head = member->type == AST_FUNCION
                                 ? &class_node->parametros
                                 : &class_node->hijo_der;
            ASTNode **tail = member->type == AST_FUNCION
                                 ? &method_tail
                                 : &field_tail;
            if (!*head)
                *head = member;
            else
                (*tail)->siguiente_hermano = member;
            *tail = member;
        }
        match(ESPECIAL, "}");
        if (peekToken() && strcmp(peekToken()->Lexema, ";") == 0)
            consumirToken();
        return class_node;
    }

    if (token_inicio_sentencia->TipoToken == PalRes &&
        strcmp(token_inicio_sentencia->Lexema, "Destruir") == 0)
    {
        struct Token *destroy_token = consumirToken();
        ASTNode *destroy_node = crearNodoAST(AST_DESTRUIR_STMT,
                                             destroy_token->Renglon,
                                             destroy_token->Columna);
        match(ESPECIAL, "(");
        destroy_node->hijo_izq = parseExpresion();
        match(ESPECIAL, ")");
        match(ESPECIAL, ";");
        return destroy_node;
    }

    if (token_inicio_sentencia->TipoToken == PalRes &&
        strcmp(token_inicio_sentencia->Lexema, "Importar") == 0)
    {
        struct Token *import_token = consumirToken();
        struct Token *path_token = peekToken();
        if (path_token == NULL || path_token->TipoToken != CAD)
        {
            fprintf(stderr, "Error de sintaxis en (R%d, C%d): Importar requiere una ruta entre comillas.\n",
                    import_token->Renglon, import_token->Columna);
            exit(EXIT_FAILURE);
        }
        consumirToken();
        ASTNode *node = crearNodoAST(AST_IMPORT, import_token->Renglon, import_token->Columna);
        node->valor.valor_cadena = strdup(path_token->Lexema);
        if (node->valor.valor_cadena[0] == '"')
        {
            size_t n = strlen(node->valor.valor_cadena);
            if (n >= 2 && node->valor.valor_cadena[n - 1] == '"')
            {
                memmove(node->valor.valor_cadena, node->valor.valor_cadena + 1, n - 2);
                node->valor.valor_cadena[n - 2] = '\0';
            }
        }
        match(ESPECIAL, ";");
        return node;
    }

    if (token_inicio_sentencia->TipoToken == PalRes &&
        strcmp(token_inicio_sentencia->Lexema, "Intentar") == 0)
    {
        struct Token *try_token = consumirToken();
        ASTNode *try_node = crearNodoAST(AST_TRY_STMT, try_token->Renglon, try_token->Columna);
        match(ESPECIAL, "{");
        try_node->hijo_izq = parseBloqueSentencias();
        match(ESPECIAL, "}");
        if (!peekToken() || strcmp(peekToken()->Lexema, "Capturar") != 0)
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): Intentar requiere un bloque Capturar.\n",
                    try_token->Renglon, try_token->Columna);
            exit(EXIT_FAILURE);
        }
        consumirToken();
        struct Token *capture_token = NULL;
        if (peekToken() && peekToken()->TipoToken == ESPECIAL &&
            strcmp(peekToken()->Lexema, "(") == 0)
        {
            match(ESPECIAL, "(");
            capture_token = peekToken();
            match(ID, NULL);
            match(ESPECIAL, ")");
        }
        match(ESPECIAL, "{");
        try_node->hijo_der = parseBloqueSentencias();
        match(ESPECIAL, "}");
        if (capture_token)
        {
            ASTNode *capture_variable = crearNodoAST(
                AST_DECLARACION_VAR,
                capture_token->Renglon,
                capture_token->Columna);
            capture_variable->declared_type_info = STRING;
            capture_variable->hijo_izq = crearNodoAST(
                AST_IDENTIFICADOR,
                capture_token->Renglon,
                capture_token->Columna);
            capture_variable->hijo_izq->valor.nombre_id = strdup(capture_token->Lexema);

            ASTNode *message_call = crearNodoAST(
                AST_LLAMADA,
                capture_token->Renglon,
                capture_token->Columna);
            message_call->hijo_izq = crearNodoAST(
                AST_IDENTIFICADOR,
                capture_token->Renglon,
                capture_token->Columna);
            message_call->hijo_izq->valor.nombre_id = strdup("UltimoError");
            capture_variable->hijo_der = message_call;

            capture_variable->siguiente_hermano = try_node->hijo_der->hijo_izq;
            try_node->hijo_der->hijo_izq = capture_variable;
        }
        return try_node;
    }
    if (token_inicio_sentencia->TipoToken == PalRes &&
        strcmp(token_inicio_sentencia->Lexema, "Lanzar") == 0)
    {
        struct Token *throw_token = consumirToken();
        ASTNode *throw_node = crearNodoAST(AST_THROW_STMT, throw_token->Renglon, throw_token->Columna);
        match(ESPECIAL, "(");
        throw_node->hijo_izq = parseExpresion();
        match(ESPECIAL, ")");
        match(ESPECIAL, ";");
        return throw_node;
    }

    if ((token_inicio_sentencia->TipoToken == PalRes || token_inicio_sentencia->TipoToken == ID))
    {
        /* A type/name followed by braces declares a user type; a type/name
           followed by parentheses declares a function. */
        struct nodo *look = token_actual_parser;

        int es_tipo_primitivo =
            token_inicio_sentencia->TipoToken == PalRes &&
            (strcmp(token_inicio_sentencia->Lexema, "Entero") == 0 ||
             strcmp(token_inicio_sentencia->Lexema, "Cadena") == 0 ||
             strcmp(token_inicio_sentencia->Lexema, "Flotante") == 0 ||
             strcmp(token_inicio_sentencia->Lexema, "Caracter") == 0 ||
             strcmp(token_inicio_sentencia->Lexema, "Booleano") == 0 ||
             strcmp(token_inicio_sentencia->Lexema, "Void") == 0 ||
             strcmp(token_inicio_sentencia->Lexema, "void") == 0);

        int es_tipo_usuario = token_inicio_sentencia->TipoToken == ID;

        if ((es_tipo_primitivo || es_tipo_usuario) &&
            look != NULL &&
            look->der != NULL &&
            look->der->info.TipoToken == ID &&
            look->der->der != NULL &&
            look->der->der->info.TipoToken == ESPECIAL &&
            (strcmp(look->der->der->info.Lexema, "{") == 0 ||
             strcmp(look->der->der->info.Lexema, "(") == 0))
        {
            struct Token *type_tok = consumirToken();
            struct Token *name_tok = consumirToken();

            if (type_tok == NULL || name_tok == NULL)
            {
                fprintf(stderr,
                        "Error de sintaxis: declaracion de funcion incompleta.\n");
                exit(EXIT_FAILURE);
            }

            ASTNode *name = crearNodoAST(AST_IDENTIFICADOR, name_tok->Renglon, name_tok->Columna);
            name->valor.nombre_id = strdup(name_tok->Lexema);

            struct Token *after_name = peekToken();
            if (after_name == NULL)
            {
                fprintf(stderr,
                        "Error de sintaxis en (R%d, C%d): se esperaba '(' o '{' despues del nombre de funcion.\n",
                        name_tok->Renglon, name_tok->Columna);
                exit(EXIT_FAILURE);
            }

            if (strcmp(after_name->Lexema, "{") == 0)
            {
                ASTNode *n = crearNodoAST(AST_DECLARACION_TIPO, type_tok->Renglon, type_tok->Columna);
                n->hijo_izq = name;
                match(ESPECIAL, "{");
                ASTNode *field_head = NULL, *field_tail = NULL;
                while (peekToken() && strcmp(peekToken()->Lexema, "}") != 0)
                {
                    ASTNode *field = parseDeclaracion();
                    match(ESPECIAL, ";");
                    if (!field_head)
                        field_head = field;
                    else
                        field_tail->siguiente_hermano = field;
                    field_tail = field;
                }
                match(ESPECIAL, "}");
                n->hijo_der = field_head;
                if (peekToken() && peekToken()->TipoToken == ESPECIAL &&
                    strcmp(peekToken()->Lexema, ";") == 0)
                    consumirToken();
                return n;
            }
            ASTNode *fn = crearNodoAST(AST_FUNCION, type_tok->Renglon, type_tok->Columna);
            fn->hijo_izq = name;
            fn->return_type = type_tok->tipoDato;
            match(ESPECIAL, "(");
            ASTNode *ph = NULL, *pt = NULL;
            while (peekToken() && strcmp(peekToken()->Lexema, ")") != 0)
            {
                struct Token *ptok = consumirToken(), *pitok = peekToken();
                if (!ptok || !pitok || pitok->TipoToken != ID)
                {
                    fprintf(stderr,
                            "Parametro invalido en (R%d, C%d): se esperaba <Tipo> <Identificador>.\n",
                            ptok ? ptok->Renglon : (pitok ? pitok->Renglon : 1),
                            ptok ? ptok->Columna : (pitok ? pitok->Columna : 1));
                    exit(EXIT_FAILURE);
                }
                consumirToken();
                ASTNode *p = crearNodoAST(AST_DECLARACION_VAR, ptok->Renglon, ptok->Columna);
                p->declared_type_info = ptok->tipoDato;
                p->hijo_izq = crearNodoAST(AST_IDENTIFICADOR, pitok->Renglon, pitok->Columna);
                p->hijo_izq->valor.nombre_id = strdup(pitok->Lexema);
                if (!ph)
                    ph = p;
                else
                    pt->siguiente_hermano = p;
                pt = p;
                if (peekToken() && strcmp(peekToken()->Lexema, ",") == 0)
                    consumirToken();
                else
                    break;
            }
            fn->parametros = ph;
            match(ESPECIAL, ")");
            match(ESPECIAL, "{");
            fn->hijo_der = parseBloqueSentencias();
            match(ESPECIAL, "}");
            return fn;
        }
        if (strcmp(token_inicio_sentencia->Lexema, "Entero") == 0 ||
            strcmp(token_inicio_sentencia->Lexema, "Cadena") == 0 ||
            strcmp(token_inicio_sentencia->Lexema, "Flotante") == 0 ||
            strcmp(token_inicio_sentencia->Lexema, "Caracter") == 0 ||
            strcmp(token_inicio_sentencia->Lexema, "Booleano") == 0)
        {

            node = parseDeclaracion();
            match(ESPECIAL, ";");
        }
        else if (token_inicio_sentencia->TipoToken == ID &&
                 token_actual_parser != NULL &&
                 token_actual_parser->der != NULL &&
                 token_actual_parser->der->info.TipoToken == ID)
        {
            node = parseDeclaracion();
            match(ESPECIAL, ";");
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Retornar") == 0)
        {
            struct Token *t = consumirToken();
            ASTNode *r = crearNodoAST(AST_RETORNAR_STMT, t->Renglon, t->Columna);
            if (peekToken() && strcmp(peekToken()->Lexema, ";") != 0)
                r->hijo_izq = parseExpresion();
            match(ESPECIAL, ";");
            return r;
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Void") == 0 || strcmp(token_inicio_sentencia->Lexema, "void") == 0)
        {
            fprintf(stderr, "Procedimiento invalido\n");
            exit(EXIT_FAILURE);
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Mostrar") == 0)
        {
            node = parseMostrarStmt();
            match(ESPECIAL, ";");
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Constante") == 0)
        {
            node = parseDeclaracionConstante();
            match(ESPECIAL, ";");
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Continuar") == 0)
        {
            struct Token *continuar_token = consumirToken();
            node = crearNodoAST(AST_CONTINUAR_STMT, continuar_token->Renglon, continuar_token->Columna);
            match(ESPECIAL, ";");
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Romper") == 0)
        {
            struct Token *romper_token = consumirToken();
            node = crearNodoAST(AST_ROMPER_STMT, romper_token->Renglon, romper_token->Columna);
            match(ESPECIAL, ";");
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Leer") == 0)
        {
            node = parseLeerStmt();
            match(ESPECIAL, ";");
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Si") == 0)
        {
            node = parseSentenciaCondicional();
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Mientras") == 0)
        {
            node = parseSentenciaBucleMientras();
        }
        else if (strcmp(token_inicio_sentencia->Lexema, "Para") == 0)
        {
            node = parseSentenciaBuclePara();
        }
        else if (token_inicio_sentencia->TipoToken == ID)
        {
            if (token_actual_parser->der && token_actual_parser->der->info.TipoToken == ESPECIAL &&
                strcmp(token_actual_parser->der->info.Lexema, "(") == 0)
            {
                node = parseFactor();
                match(ESPECIAL, ";");
                return node;
            }
            node = parseAsignacion();
            match(ESPECIAL, ";");
        }
        else
        {
            fprintf(stderr, "Error de sintaxis en (R%d, C%d): Palabra reservada inesperada para el inicio de una sentencia/declaración: '%s'.\n",
                    token_inicio_sentencia->Renglon, token_inicio_sentencia->Columna, token_inicio_sentencia->Lexema);
            exit(EXIT_FAILURE);
        }
    }
    else if (token_inicio_sentencia->TipoToken == ID)
    {
        if (token_actual_parser->der && token_actual_parser->der->info.TipoToken == ESPECIAL &&
            strcmp(token_actual_parser->der->info.Lexema, "(") == 0)
        {
            node = parseFactor();
            match(ESPECIAL, ";");
            return node;
        }
        node = parseAsignacion();
        match(ESPECIAL, ";");
    }
    else
    {
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Token inesperado para el inicio de una sentencia/declaración: '%s'.\n",
                token_inicio_sentencia->Renglon, token_inicio_sentencia->Columna, token_inicio_sentencia->Lexema);
        exit(EXIT_FAILURE);
    }

    return node;
}

ASTNode *parseDeclaracion(void)
{
    struct Token *tipo_token_consumido = consumirToken();
    int renglon = tipo_token_consumido->Renglon;
    int columna = tipo_token_consumido->Columna;

    struct Token *id_token = peekToken();
    if (id_token == NULL || id_token->TipoToken != ID)
    {
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba un identificador después del tipo de dato.\n",
                id_token ? id_token->Renglon : renglon, id_token ? id_token->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ID, NULL);

    ASTNode *id_node = crearNodoAST(AST_IDENTIFICADOR, id_token->Renglon, id_token->Columna);
    id_node->valor.nombre_id = strdup(id_token->Lexema);

    ASTNode *declaracion_node = crearNodoAST(AST_DECLARACION_VAR, renglon, columna);
    declaracion_node->hijo_izq = id_node;
    declaracion_node->declared_type_info = tipo_token_consumido->tipoDato;
    if (tipo_token_consumido->TipoToken == ID)
        declaracion_node->tipo_nombre = strdup(tipo_token_consumido->Lexema);

    if (peekToken() != NULL && peekToken()->TipoToken == ESPECIAL &&
        strcmp(peekToken()->Lexema, "[") == 0)
    {
        match(ESPECIAL, "[");
        struct Token *size_token = peekToken();
        match(NUM, NULL);
        if (size_token->tipoDato != INT)
        {
            fprintf(stderr, "Error de sintaxis: el tamaño del array debe ser un entero.\n");
            exit(EXIT_FAILURE);
        }
        int size = (int)strtod(size_token->Lexema, NULL);
        if (size <= 0)
        {
            fprintf(stderr, "Error de sintaxis: el tamaño del array debe ser positivo.\n");
            exit(EXIT_FAILURE);
        }
        match(ESPECIAL, "]");

        ASTNode *head = NULL;
        ASTNode *tail = NULL;
        for (int i = 0; i < size; i++)
        {
            ASTNode *element = (i == 0) ? declaracion_node : crearNodoAST(AST_DECLARACION_VAR, renglon, columna);
            if (i > 0)
            {
                ASTNode *element_id = crearNodoAST(AST_IDENTIFICADOR, id_token->Renglon, id_token->Columna);
                char element_name[256];
                snprintf(element_name, sizeof(element_name), "%s__%d", id_token->Lexema, i);
                element_id->valor.nombre_id = strdup(element_name);
                element->hijo_izq = element_id;
                element->declared_type_info = declaracion_node->declared_type_info;
            }
            else
            {
                /* El primer elemento conserva el nombre base del array. */
            }
            if (head == NULL)
                head = element;
            else
                tail->siguiente_hermano = element;
            tail = element;
        }

        if (peekToken() != NULL && peekToken()->TipoToken == OPASIGN)
        {
            consumirToken();
            match(ESPECIAL, "{");
            for (int i = 0; i < size; i++)
            {
                ASTNode *value = parseExpresion();
                ASTNode *element = head;
                for (int j = 0; j < i; j++)
                    element = element->siguiente_hermano;
                element->hijo_der = value;
                if (i + 1 < size)
                    match(ESPECIAL, ",");
            }
            match(ESPECIAL, "}");
        }
        return head;
    }

    if (strcmp(tipo_token_consumido->Lexema, "Entero") == 0)
    {
        declaracion_node->declared_type_info = INT;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Cadena") == 0)
    {
        declaracion_node->declared_type_info = STRING;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Flotante") == 0)
    {
        declaracion_node->declared_type_info = FLOAT;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Caracter") == 0)
    {
        declaracion_node->declared_type_info = CHAR;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Booleano") == 0)
    {
        declaracion_node->declared_type_info = BOOL;
    }
    else
    {
        declaracion_node->declared_type_info = OTRO;
    }

    struct Token *assign_token = peekToken();
    if (assign_token != NULL && assign_token->TipoToken == OPASIGN && strcmp(assign_token->Lexema, "=") == 0)
    {
        consumirToken();
        ASTNode *expr_node = parseExpresion();
        if (expr_node == NULL)
        {
            fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba una expresión de inicialización.\n",
                    peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
            exit(EXIT_FAILURE);
        }
        declaracion_node->hijo_der = expr_node;
    }
    return declaracion_node;
}

ASTNode *parseDeclaracionConstante(void)
{
    struct Token *const_token = consumirToken();
    int renglon = const_token->Renglon;
    int columna = const_token->Columna;

    struct Token *tipo_token_consumido = consumirToken();
    if (tipo_token_consumido == NULL || tipo_token_consumido->TipoToken != PalRes ||
        (strcmp(tipo_token_consumido->Lexema, "Entero") != 0 &&
         strcmp(tipo_token_consumido->Lexema, "Cadena") != 0 &&
         strcmp(tipo_token_consumido->Lexema, "Flotante") != 0 &&
         strcmp(tipo_token_consumido->Lexema, "Caracter") != 0 &&
         strcmp(tipo_token_consumido->Lexema, "Booleano") != 0))
    {
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba un tipo de dato (Entero, Cadena, etc.) después de 'Constante'.\n",
                tipo_token_consumido ? tipo_token_consumido->Renglon : renglon, tipo_token_consumido ? tipo_token_consumido->Columna : columna);
        exit(EXIT_FAILURE);
    }

    struct Token *id_token = peekToken();
    if (id_token == NULL || id_token->TipoToken != ID)
    {
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba un identificador para la constante.\n",
                id_token ? id_token->Renglon : renglon, id_token ? id_token->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ID, NULL);

    ASTNode *id_node = crearNodoAST(AST_IDENTIFICADOR, id_token->Renglon, id_token->Columna);
    id_node->valor.nombre_id = strdup(id_token->Lexema);
    id_node->tipoconstante = CONSTANTE_SIMBOLICA;

    ASTNode *expr_node = NULL;

    if (peekToken()->TipoToken == OPASIGN)
    {
        consumirToken();
        expr_node = parseExpresion();
        if (expr_node == NULL)
        {
            fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba una expresión de inicialización para la constante después de '='.\n",
                    peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
            exit(EXIT_FAILURE);
        }
    }

    ASTNode *const_decl_node = crearNodoAST(AST_DECLARACION_CONST, renglon, columna);
    const_decl_node->hijo_izq = id_node;
    const_decl_node->hijo_der = expr_node;

    if (strcmp(tipo_token_consumido->Lexema, "Entero") == 0)
    {
        const_decl_node->declared_type_info = INT;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Cadena") == 0)
    {
        const_decl_node->declared_type_info = STRING;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Flotante") == 0)
    {
        const_decl_node->declared_type_info = FLOAT;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Caracter") == 0)
    {
        const_decl_node->declared_type_info = CHAR;
    }
    else if (strcmp(tipo_token_consumido->Lexema, "Booleano") == 0)
    {
        const_decl_node->declared_type_info = BOOL;
    }
    else
    {
        fprintf(stderr, "Error interno: Tipo de dato '%s' no reconocido en declaración de constante.\n", tipo_token_consumido->Lexema);
        const_decl_node->declared_type_info = TIPO_ERROR;
    }

    return const_decl_node;
}

ASTNode *clonarSubarbol(const ASTNode *node)
{
    if (node == NULL)
        return NULL;

    ASTNode *copy = crearNodoAST(
        node->type,
        node->renglon,
        node->columna);

    if (copy == NULL)
        return NULL;

    copy->declared_type_info = node->declared_type_info;
    copy->resolved_type = node->resolved_type;
    copy->tipoconstante = node->tipoconstante;
    copy->return_type = node->return_type;
    copy->acceso_miembro = node->acceso_miembro;
    copy->es_virtual = node->es_virtual;
    copy->es_override = node->es_override;
    copy->es_clase = node->es_clase;
    if (node->receptor_nombre)
        copy->receptor_nombre = strdup(node->receptor_nombre);

    switch (node->type)
    {
    case AST_IDENTIFICADOR:
        if (node->valor.nombre_id != NULL)
            copy->valor.nombre_id = strdup(node->valor.nombre_id);
        break;

    case AST_LITERAL_CADENA:
    case AST_IMPORT:
        if (node->valor.valor_cadena != NULL)
            copy->valor.valor_cadena = strdup(node->valor.valor_cadena);
        break;

    default:
        copy->valor.valor_numero = node->valor.valor_numero;
        break;
    }

    if (node->tipo_nombre != NULL)
        copy->tipo_nombre = strdup(node->tipo_nombre);

    if (node->ir_result_name != NULL)
        copy->ir_result_name = strdup(node->ir_result_name);

    copy->parametros = clonarSubarbol(node->parametros);
    copy->symbol_scope = node->symbol_scope;
    copy->hijo_izq = clonarSubarbol(node->hijo_izq);
    copy->hijo_der = clonarSubarbol(node->hijo_der);
    copy->siguiente_hermano = NULL;

    return copy;
}

ASTNode *parseAsignacion(void)
{
    struct Token *id_token = peekToken();

    if (id_token == NULL || id_token->TipoToken != ID)
    {
        fprintf(stderr,
                "Error de sintaxis: se esperaba un identificador en una asignación.\n");
        exit(EXIT_FAILURE);
    }

    match(ID, NULL);

    ASTNode *lhs = crearNodoAST(
        AST_IDENTIFICADOR,
        id_token->Renglon,
        id_token->Columna);

    lhs->valor.nombre_id = strdup(id_token->Lexema);

    /* Permite:
       objeto.campo
       arreglo[indice]
       arreglo[indice].campo
    */
    while (peekToken() != NULL)
    {
        struct Token *next = peekToken();

        if (next->TipoToken == ESPECIAL &&
            strcmp(next->Lexema, ".") == 0)
        {
            match(ESPECIAL, ".");

            struct Token *field_token = peekToken();
            if (field_token == NULL || field_token->TipoToken != ID)
            {
                fprintf(stderr,
                        "Error de sintaxis en (R%d, C%d): se esperaba un campo después de '.'.\n",
                        id_token->Renglon, id_token->Columna);
                exit(EXIT_FAILURE);
            }

            match(ID, NULL);

            if (lhs->type != AST_IDENTIFICADOR)
            {
                fprintf(stderr,
                        "Error de sintaxis en (R%d, C%d): acceso a miembros no soportado sobre esta expresión.\n",
                        field_token->Renglon, field_token->Columna);
                exit(EXIT_FAILURE);
            }

            char member_name[256];
            snprintf(
                member_name,
                sizeof(member_name),
                "%s__%s",
                lhs->valor.nombre_id,
                field_token->Lexema);

            if (!lhs->tipo_nombre)
                lhs->tipo_nombre = strdup(lhs->valor.nombre_id);
            if (!lhs->receptor_nombre)
                lhs->receptor_nombre = strdup(lhs->valor.nombre_id);
            free(lhs->ir_result_name);
            lhs->ir_result_name = strdup(field_token->Lexema);

            free(lhs->valor.nombre_id);
            lhs->valor.nombre_id = strdup(member_name);
            continue;
        }

        if (next->TipoToken == ESPECIAL &&
            strcmp(next->Lexema, "[") == 0)
        {
            int renglon = next->Renglon;
            int columna = next->Columna;

            match(ESPECIAL, "[");

            ASTNode *index_expr = parseExpresion();

            if (index_expr == NULL)
            {
                fprintf(stderr,
                        "Error de sintaxis en (R%d, C%d): se esperaba una expresión dentro de '[]'.\n",
                        renglon, columna);
                exit(EXIT_FAILURE);
            }

            match(ESPECIAL, "]");

            ASTNode *array_access = crearNodoAST(
                AST_ACCESO_ARRAY,
                renglon,
                columna);

            array_access->hijo_izq = lhs;
            array_access->hijo_der = index_expr;

            lhs = array_access;
            continue;
        }

        break;
    }

    struct Token *next = peekToken();

    if (next == NULL)
    {
        fprintf(stderr,
                "Error de sintaxis: se esperaba una asignación después del identificador.\n");
        exit(EXIT_FAILURE);
    }

    /*
     * x = expr
     * arreglo[i] = expr
     */
    if (next->TipoToken == OPASIGN &&
        strcmp(next->Lexema, "=") == 0)
    {
        consumirToken();

        ASTNode *expr_node = parseExpresion();

        if (expr_node == NULL)
        {
            fprintf(stderr,
                    "Error de sintaxis en (R%d, C%d): se esperaba una expresión después de '='.\n",
                    next->Renglon, next->Columna);
            exit(EXIT_FAILURE);
        }

        ASTNode *asignacion_node = crearNodoAST(
            AST_ASIGNACION_STMT,
            id_token->Renglon,
            id_token->Columna);

        asignacion_node->hijo_izq = lhs;
        asignacion_node->hijo_der = expr_node;

        return asignacion_node;
    }

    /*
     * x += expr
     * x -= expr
     * x *= expr
     * x /= expr
     * x %= expr
     *
     * Se normalizan a:
     * x = x + expr
     * x = x - expr
     * ...
     */
    if (next->TipoToken == OPASIGN &&
        (strcmp(next->Lexema, "+=") == 0 ||
         strcmp(next->Lexema, "-=") == 0 ||
         strcmp(next->Lexema, "*=") == 0 ||
         strcmp(next->Lexema, "/=") == 0 ||
         strcmp(next->Lexema, "%=") == 0 ||
         strcmp(next->Lexema, "&=") == 0 ||
         strcmp(next->Lexema, "|=") == 0 ||
         strcmp(next->Lexema, "^=") == 0 ||
         strcmp(next->Lexema, "<<=") == 0 ||
         strcmp(next->Lexema, ">>=") == 0))
    {
        struct Token *op_token = consumirToken();

        ASTNode *rhs_expr = parseExpresion();

        if (rhs_expr == NULL)
        {
            fprintf(stderr,
                    "Error de sintaxis en (R%d, C%d): se esperaba una expresión después de '%s'.\n",
                    op_token->Renglon,
                    op_token->Columna,
                    op_token->Lexema);
            exit(EXIT_FAILURE);
        }

        /*
         * El l-value debe leerse para poder construir:
         *
         * x += y
         *
         * como:
         *
         * x = x + y
         *
         * Para variables simples se puede reutilizar el nombre.
         * Para arrays necesitamos clonar el árbol completo.
         */
        ASTNode *lhs_value = clonarSubarbol(lhs);

        ASTNode *op_node = NULL;

        if (strcmp(op_token->Lexema, "+=") == 0)
            op_node = crearNodoAST(AST_SUMA_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "-=") == 0)
            op_node = crearNodoAST(AST_RESTA_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "*=") == 0)
            op_node = crearNodoAST(AST_MULT_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "/=") == 0)
            op_node = crearNodoAST(AST_DIV_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "%=") == 0)
            op_node = crearNodoAST(AST_MOD_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "&=") == 0)
            op_node = crearNodoAST(AST_BIT_AND_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "|=") == 0)
            op_node = crearNodoAST(AST_BIT_OR_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "^=") == 0)
            op_node = crearNodoAST(AST_BIT_XOR_EXPR, op_token->Renglon, op_token->Columna);
        else if (strcmp(op_token->Lexema, "<<=") == 0)
            op_node = crearNodoAST(AST_SHIFT_LEFT_EXPR, op_token->Renglon, op_token->Columna);
        else
            op_node = crearNodoAST(AST_SHIFT_RIGHT_EXPR, op_token->Renglon, op_token->Columna);

        op_node->hijo_izq = lhs_value;
        op_node->hijo_der = rhs_expr;

        ASTNode *asignacion_node = crearNodoAST(
            AST_ASIGNACION_STMT,
            id_token->Renglon,
            id_token->Columna);

        asignacion_node->hijo_izq = lhs;
        asignacion_node->hijo_der = op_node;

        return asignacion_node;
    }

    /*
     * x++
     * x--
     * arreglo[i]++
     * arreglo[i]--
     */
    if (strcmp(next->Lexema, "++") == 0 ||
        strcmp(next->Lexema, "--") == 0)
    {
        struct Token *op_token = consumirToken();

        ASTNode *lhs_value = clonarSubarbol(lhs);

        ASTNode *literal_one = crearNodoAST(
            AST_LITERAL_ENTERO,
            op_token->Renglon,
            op_token->Columna);

        literal_one->valor.valor_entero = 1;
        literal_one->declared_type_info = INT;

        ASTNode *op_node;

        if (strcmp(op_token->Lexema, "++") == 0)
        {
            op_node = crearNodoAST(
                AST_SUMA_EXPR,
                op_token->Renglon,
                op_token->Columna);
        }
        else
        {
            op_node = crearNodoAST(
                AST_RESTA_EXPR,
                op_token->Renglon,
                op_token->Columna);
        }

        op_node->hijo_izq = lhs_value;
        op_node->hijo_der = literal_one;

        ASTNode *asignacion_node = crearNodoAST(
            AST_ASIGNACION_STMT,
            id_token->Renglon,
            id_token->Columna);

        asignacion_node->hijo_izq = lhs;
        asignacion_node->hijo_der = op_node;

        return asignacion_node;
    }

    fprintf(
        stderr,
        "Error de sintaxis en (R%d, C%d): se esperaba '=', '+=', '-=', '*=', '/=', '%%=', '++' o '--' después del identificador. Se encontró '%s'.\n",
        next->Renglon,
        next->Columna,
        next->Lexema);

    exit(EXIT_FAILURE);

    return NULL;
}

ASTNode *parseUpdateStatement(void)
{
    ASTNode *stmt_node = NULL;
    struct Token *first_token = peekToken();
    if (first_token == NULL)
    {
        return NULL;
    }

    if (first_token->TipoToken == ESPECIAL && (strcmp(first_token->Lexema, ")") == 0 || strcmp(first_token->Lexema, ";") == 0))
    {
        return NULL;
    }

    if (first_token->TipoToken == ID)
    {

        struct nodo *next_token_node_ll = token_actual_parser->der;
        if (next_token_node_ll != NULL && next_token_node_ll->info.TipoToken == UNARIO)
        {
            if (strcmp(next_token_node_ll->info.Lexema, "++") == 0 || strcmp(next_token_node_ll->info.Lexema, "--") == 0)
            {

                struct Token *id_token = consumirToken();

                ASTNode *id_node_lhs = crearNodoAST(AST_IDENTIFICADOR, id_token->Renglon, id_token->Columna);
                id_node_lhs->valor.nombre_id = strdup(id_token->Lexema);

                ASTNode *id_node_rhs_expr = crearNodoAST(AST_IDENTIFICADOR, id_token->Renglon, id_token->Columna);
                id_node_rhs_expr->valor.nombre_id = strdup(id_token->Lexema);

                struct Token *op_token = consumirToken();

                ASTNode *literal_one = crearNodoAST(AST_LITERAL_ENTERO, op_token->Renglon, op_token->Columna);
                literal_one->valor.valor_entero = 1;
                literal_one->declared_type_info = INT;

                ASTNode *binary_op_expr;
                if (strcmp(op_token->Lexema, "++") == 0)
                {
                    binary_op_expr = crearNodoAST(AST_SUMA_EXPR, op_token->Renglon, op_token->Columna);
                }
                else
                {
                    binary_op_expr = crearNodoAST(AST_RESTA_EXPR, op_token->Renglon, op_token->Columna);
                }
                binary_op_expr->hijo_izq = id_node_rhs_expr;
                binary_op_expr->hijo_der = literal_one;

                stmt_node = crearNodoAST(AST_ASIGNACION_STMT, id_token->Renglon, id_token->Columna);
                stmt_node->hijo_izq = id_node_lhs;
                stmt_node->hijo_der = binary_op_expr;

                return stmt_node;
            }
        }
    }

    stmt_node = parseAsignacion();
    if (stmt_node != NULL)
    {
        return stmt_node;
    }

    fprintf(stderr, "Error de sintaxis (R%d, C%d): Sentencia de actualización no reconocida en 'Para'.\n",
            first_token->Renglon, first_token->Columna);
    exit(EXIT_FAILURE);
    return NULL;
}

ASTNode *parseMostrarStmt(void)
{
    struct Token *mostrar_token = consumirToken();
    int renglon = mostrar_token->Renglon;
    int columna = mostrar_token->Columna;

    ASTNode *mostrar_node = crearNodoAST(AST_MOSTRAR_STMT, renglon, columna);

    match(ESPECIAL, "(");

    ASTNode *first_arg_expr = parseExpresion();
    if (first_arg_expr == NULL)
    {
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba al menos una expresión como argumento en Mostrar().\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }
    mostrar_node->hijo_izq = first_arg_expr;

    ASTNode *current_arg_tail = first_arg_expr;

    while (peekToken() != NULL &&
           peekToken()->TipoToken == ESPECIAL && strcmp(peekToken()->Lexema, ",") == 0)
    {
        consumirToken();

        ASTNode *next_arg_expr = parseExpresion();
        if (next_arg_expr == NULL)
        {
            fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba una expresión después de la coma en Mostrar().\n",
                    peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
            exit(EXIT_FAILURE);
        }

        current_arg_tail->siguiente_hermano = next_arg_expr;
        current_arg_tail = next_arg_expr;
    }

    match(ESPECIAL, ")");

    return mostrar_node;
}
ASTNode *parseLeerStmt(void)
{
    struct Token *mostrar_token = consumirToken();
    int renglon = mostrar_token->Renglon;
    int columna = mostrar_token->Columna;

    match(ESPECIAL, "(");
    ASTNode *expr_node = parseExpresion();
    if (expr_node == NULL)
    {
        fprintf(stderr, "Error de sintaxis en (R%d, C%d): Se esperaba una expresión dentro de Leer().\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ESPECIAL, ")");

    ASTNode *mostrar_node = crearNodoAST(AST_LEER_STMT, renglon, columna);
    mostrar_node->hijo_izq = expr_node;
    return mostrar_node;
}

ASTNode *parseBloqueSentencias(void)
{
    ASTNode *block_node = crearNodoAST(AST_BLOQUE,
                                       peekToken() ? peekToken()->Renglon : 0,
                                       peekToken() ? peekToken()->Columna : 0);
    block_node->hijo_izq = parseListaSentencias();
    return block_node;
}

ASTNode *parseExpresion(void)
{
    ASTNode *condition = parseExpresionOR();

    /*
     * operador ternario:
     *
     * condicion ? expresion_verdadera : expresion_falsa
     *
     * Se hace aquí, por debajo de ||, para que:
     *
     * a || b ? x : y
     *
     * se interprete como:
     *
     * (a || b) ? x : y
     */
    if (peekToken() != NULL &&
        peekToken()->TipoToken == ESPECIAL &&
        strcmp(peekToken()->Lexema, "?") == 0)
    {
        struct Token *question = consumirToken();

        ASTNode *true_expr = parseExpresion();

        match(ESPECIAL, ":");

        ASTNode *false_expr = parseExpresion();

        if (true_expr == NULL || false_expr == NULL)
        {
            fprintf(stderr,
                    "Error de sintaxis en (R%d, C%d): el operador ternario requiere las expresiones 'verdadero' y 'falso'.\n",
                    question->Renglon,
                    question->Columna);
            exit(EXIT_FAILURE);
        }

        ASTNode *ternary = crearNodoAST(
            AST_TERNARIO_EXPR,
            question->Renglon,
            question->Columna);

        ternary->hijo_izq = condition;
        ternary->hijo_der = true_expr;

        /*
         * El tercer operando usa el siguiente_hermano del
         * segundo para mantener el AST de tres expresiones
         * sin cambiar todavía la estructura base de ASTNode.
         */
        true_expr->siguiente_hermano = false_expr;

        return ternary;
    }

    return condition;
}

ASTNode *parseExpresionOR(void)
{
    ASTNode *left_expr = parseExpresionAND();

    struct Token *op_token = peekToken();
    while (op_token != NULL && op_token->TipoToken == OPLOG && strcmp(op_token->Lexema, "||") == 0)
    {
        consumirToken();
        ASTNode *new_expr_node = crearNodoAST(AST_OR_EXPR, op_token->Renglon, op_token->Columna);
        new_expr_node->hijo_izq = left_expr;
        new_expr_node->hijo_der = parseExpresionAND();
        if (new_expr_node->hijo_der == NULL)
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión después del operador 'OR'.\n",
                    op_token->Renglon, op_token->Columna);
            exit(EXIT_FAILURE);
        }

        left_expr = new_expr_node;
        op_token = peekToken();
    }
    return left_expr;
}

ASTNode *parseExpresionAND(void)
{
    ASTNode *left_expr = parseExpresionBitwiseOR();

    struct Token *op_token = peekToken();
    while (op_token != NULL && op_token->TipoToken == OPLOG && strcmp(op_token->Lexema, "&&") == 0)
    {
        consumirToken();
        ASTNode *new_expr_node = crearNodoAST(AST_AND_EXPR, op_token->Renglon, op_token->Columna);
        new_expr_node->hijo_izq = left_expr;
        new_expr_node->hijo_der = parseExpresionBitwiseOR();
        if (new_expr_node->hijo_der == NULL)
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión después del operador 'AND'.\n",
                    op_token->Renglon, op_token->Columna);
            exit(EXIT_FAILURE);
        }

        left_expr = new_expr_node;
        op_token = peekToken();
    }
    return left_expr;
}
ASTNode *parseExpresionNOT(void)
{
    return parseFactor();
}

static ASTNode *parse_binario_bitwise(ASTNode *left, const char *const *operators,
                                      const enum ASTNodeType *types, size_t count,
                                      ASTNode *(*parse_next)(void))
{
    struct Token *token = peekToken();
    while (token && token->TipoToken == OPAR)
    {
        size_t i = 0;
        while (i < count && strcmp(token->Lexema, operators[i]) != 0)
            ++i;
        if (i == count)
            break;
        consumirToken();
        ASTNode *binary = crearNodoAST(types[i], token->Renglon, token->Columna);
        binary->hijo_izq = left;
        binary->hijo_der = parse_next();
        if (!binary->hijo_der)
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): falta operando despues de '%s'.\n",
                    token->Renglon, token->Columna, token->Lexema);
            exit(EXIT_FAILURE);
        }
        left = binary;
        token = peekToken();
    }
    return left;
}

static ASTNode *parse_shift(void)
{
    static const char *const ops[] = {"<<", ">>"};
    static const enum ASTNodeType types[] = {AST_SHIFT_LEFT_EXPR, AST_SHIFT_RIGHT_EXPR};
    return parse_binario_bitwise(parseExpresionAritmetica(), ops, types, 2,
                                 parseExpresionAritmetica);
}

static ASTNode *parse_bitwise_and(void)
{
    static const char *const ops[] = {"&"};
    static const enum ASTNodeType types[] = {AST_BIT_AND_EXPR};
    return parse_binario_bitwise(parseExpresionComparacion(), ops, types, 1, parseExpresionComparacion);
}

static ASTNode *parse_bitwise_xor(void)
{
    static const char *const ops[] = {"^"};
    static const enum ASTNodeType types[] = {AST_BIT_XOR_EXPR};
    return parse_binario_bitwise(parse_bitwise_and(), ops, types, 1, parse_bitwise_and);
}

static ASTNode *parseExpresionBitwiseOR(void)
{
    static const char *const ops[] = {"|"};
    static const enum ASTNodeType types[] = {AST_BIT_OR_EXPR};
    return parse_binario_bitwise(parse_bitwise_xor(), ops, types, 1, parse_bitwise_xor);
}
ASTNode *parseExpresionComparacion(void)
{
    ASTNode *left_expr = parse_shift();

    struct Token *op_token = peekToken();
    if (op_token != NULL && op_token->TipoToken == OPCOMP)
    {
        enum ASTNodeType comparison_type = -1;

        if (strcmp(op_token->Lexema, "==") == 0)
        {
            comparison_type = AST_IGUAL_EXPR;
        }
        else if (strcmp(op_token->Lexema, "!=") == 0)
        {
            comparison_type = AST_DIFERENTE_EXPR;
        }
        else if (strcmp(op_token->Lexema, "<") == 0)
        {
            comparison_type = AST_MENOR_QUE_EXPR;
        }
        else if (strcmp(op_token->Lexema, ">") == 0)
        {
            comparison_type = AST_MAYOR_QUE_EXPR;
        }
        else if (strcmp(op_token->Lexema, "<=") == 0)
        {
            comparison_type = AST_MENOR_IGUAL_EXPR;
        }
        else if (strcmp(op_token->Lexema, ">=") == 0)
        {
            comparison_type = AST_MAYOR_IGUAL_EXPR;
        }
        else
        {
            return left_expr;
        }

        consumirToken();

        ASTNode *right_expr = parse_shift();

        ASTNode *newNode = crearNodoAST(comparison_type, op_token->Renglon, op_token->Columna);

        newNode->hijo_izq = left_expr;
        newNode->hijo_der = right_expr;

        return newNode;
    }

    return left_expr;
}

ASTNode *parseExpresionAritmetica(void)
{
    ASTNode *expr_node = parseTermino();

    struct Token *op_token = peekToken();
    while (op_token != NULL && op_token->TipoToken == OPAR &&
           (strcmp(op_token->Lexema, "+") == 0 || strcmp(op_token->Lexema, "-") == 0))
    {

        consumirToken();

        ASTNode *new_expr_node = NULL;
        if (strcmp(op_token->Lexema, "+") == 0)
        {
            new_expr_node = crearNodoAST(AST_SUMA_EXPR, op_token->Renglon, op_token->Columna);
        }
        else
        {
            new_expr_node = crearNodoAST(AST_RESTA_EXPR, op_token->Renglon, op_token->Columna);
        }

        new_expr_node->hijo_izq = expr_node;
        new_expr_node->hijo_der = parseTermino();
        if (new_expr_node->hijo_der == NULL)
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión después de '%s'.\n",
                    op_token->Renglon, op_token->Columna, op_token->Lexema);
            exit(EXIT_FAILURE);
        }

        expr_node = new_expr_node;
        op_token = peekToken();
    }
    return expr_node;
}

ASTNode *parseTermino(void)
{
    ASTNode *term_node = parseFactor();

    struct Token *op_token = peekToken();
    while (op_token != NULL && op_token->TipoToken == 4 &&
           (strcmp(op_token->Lexema, "*") == 0 || strcmp(op_token->Lexema, "/") == 0 ||
            strcmp(op_token->Lexema, "%") == 0))
    {

        consumirToken();

        ASTNode *new_term_node = NULL;
        if (strcmp(op_token->Lexema, "*") == 0)
        {
            new_term_node = crearNodoAST(AST_MULT_EXPR, op_token->Renglon, op_token->Columna);
        }
        else if (strcmp(op_token->Lexema, "/") == 0)
        {
            new_term_node = crearNodoAST(AST_DIV_EXPR, op_token->Renglon, op_token->Columna);
        }
        else
        {
            new_term_node = crearNodoAST(AST_MOD_EXPR, op_token->Renglon, op_token->Columna);
        }

        new_term_node->hijo_izq = term_node;
        new_term_node->hijo_der = parseFactor();
        if (new_term_node->hijo_der == NULL)
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión después de '%s'.\n",
                    op_token->Renglon, op_token->Columna, op_token->Lexema);
            exit(EXIT_FAILURE);
        }

        term_node = new_term_node;
        op_token = peekToken();
    }
    return term_node;
}
ASTNode *parseFactor(void)
{
    struct Token *current_token = peekToken();
    ASTNode *node = NULL;

    if (current_token == NULL)
    {
        fprintf(stderr,
                "Error de sintaxis en (R%d, C%d): se esperaba un factor.\n",
                token_actual_parser && token_actual_parser->izq
                    ? token_actual_parser->izq->info.Renglon
                    : 1,
                token_actual_parser && token_actual_parser->izq
                    ? token_actual_parser->izq->info.Columna
                    : 1);
        exit(EXIT_FAILURE);
    }

    switch (current_token->TipoToken)
    {
    case ID:
    {
        match(ID, NULL);

        ASTNode *base = crearNodoAST(
            AST_IDENTIFICADOR,
            current_token->Renglon,
            current_token->Columna);

        base->valor.nombre_id = strdup(current_token->Lexema);
        node = base;

        /*
         * Llamada a función:
         * funcion(...)
         */
        if (peekToken() &&
            strcmp(peekToken()->Lexema, "(") == 0)
        {
            ASTNode *call = crearNodoAST(
                AST_LLAMADA,
                current_token->Renglon,
                current_token->Columna);

            call->hijo_izq = node;

            match(ESPECIAL, "(");

            ASTNode *ah = NULL;
            ASTNode *at = NULL;

            while (peekToken() &&
                   strcmp(peekToken()->Lexema, ")") != 0)
            {
                ASTNode *arg = parseExpresion();

                if (!ah)
                    ah = arg;
                else
                    at->siguiente_hermano = arg;

                at = arg;

                if (peekToken() &&
                    strcmp(peekToken()->Lexema, ",") == 0)
                {
                    consumirToken();
                }
                else
                {
                    break;
                }
            }

            call->hijo_der = ah;
            match(ESPECIAL, ")");

            node = call;
        }

        /*
         * Postfijos:
         *
         * objeto.campo
         * arreglo[indice]
         *
         * Se permite más de uno:
         *
         * arreglo[i][j]
         */
        while (peekToken() != NULL)
        {
            struct Token *next = peekToken();

            if (next->TipoToken == ESPECIAL &&
                strcmp(next->Lexema, ".") == 0)
            {
                match(ESPECIAL, ".");

                struct Token *field_token = peekToken();
                match(ID, NULL);

                if (peekToken() && strcmp(peekToken()->Lexema, "(") == 0)
                {
                    if (node->type != AST_IDENTIFICADOR)
                    {
                        fprintf(stderr,
                                "Error de sintaxis en (R%d, C%d): el receptor del metodo debe ser un identificador.\n",
                                field_token->Renglon, field_token->Columna);
                        exit(EXIT_FAILURE);
                    }

                    ASTNode *method = crearNodoAST(AST_LLAMADA,
                                                   field_token->Renglon,
                                                   field_token->Columna);
                    method->hijo_izq = crearNodoAST(AST_IDENTIFICADOR,
                                                    field_token->Renglon,
                                                    field_token->Columna);
                    method->hijo_izq->valor.nombre_id = strdup(field_token->Lexema);
                    method->tipo_nombre = strdup(node->valor.nombre_id);
                    method->receptor_nombre = strdup(node->valor.nombre_id);
                    method->parametros = node;

                    match(ESPECIAL, "(");
                    ASTNode *arg_head = NULL;
                    ASTNode *arg_tail = NULL;
                    while (peekToken() && strcmp(peekToken()->Lexema, ")") != 0)
                    {
                        ASTNode *arg = parseExpresion();
                        if (!arg_head)
                            arg_head = arg;
                        else
                            arg_tail->siguiente_hermano = arg;
                        arg_tail = arg;
                        if (peekToken() && strcmp(peekToken()->Lexema, ",") == 0)
                            consumirToken();
                        else
                            break;
                    }
                    method->hijo_der = arg_head;
                    match(ESPECIAL, ")");
                    node = method;
                    continue;
                }

                if (node->type != AST_IDENTIFICADOR)
                {
                    fprintf(stderr,
                            "Error de sintaxis en (R%d, C%d): acceso a campo no soportado sobre esta expresión.\n",
                            field_token->Renglon,
                            field_token->Columna);
                    exit(EXIT_FAILURE);
                }

                char member_name[256];

                snprintf(
                    member_name,
                    sizeof(member_name),
                    "%s__%s",
                    node->valor.nombre_id,
                    field_token->Lexema);

                if (!node->tipo_nombre)
                    node->tipo_nombre = strdup(node->valor.nombre_id);
                if (!node->receptor_nombre)
                    node->receptor_nombre = strdup(node->valor.nombre_id);
                free(node->ir_result_name);
                node->ir_result_name = strdup(field_token->Lexema);

                free(node->valor.nombre_id);
                node->valor.nombre_id = strdup(member_name);

                continue;
            }

            if (next->TipoToken == ESPECIAL &&
                strcmp(next->Lexema, "[") == 0)
            {
                int renglon = next->Renglon;
                int columna = next->Columna;

                match(ESPECIAL, "[");

                ASTNode *index_expr = parseExpresion();

                if (index_expr == NULL)
                {
                    fprintf(stderr,
                            "Error de sintaxis en (R%d, C%d): se esperaba una expresión dentro de '[]'.\n",
                            renglon,
                            columna);
                    exit(EXIT_FAILURE);
                }

                match(ESPECIAL, "]");

                ASTNode *array_access = crearNodoAST(
                    AST_ACCESO_ARRAY,
                    renglon,
                    columna);

                array_access->hijo_izq = node;
                array_access->hijo_der = index_expr;

                node = array_access;

                continue;
            }

            break;
        }

        break;
    }

    case NUM:
        match(NUM, NULL);

        if (current_token->tipoDato == INT)
        {
            node = crearNodoAST(
                AST_LITERAL_ENTERO,
                current_token->Renglon,
                current_token->Columna);

            errno = 0;

            char *end = NULL;

            node->valor.valor_entero =
                strtoll(current_token->Lexema, &end, 10);

            if (errno == ERANGE ||
                end == current_token->Lexema ||
                *end != '\0')
            {
                fprintf(stderr,
                        "Error de sintaxis (R%d, C%d): entero fuera del rango de 64 bits.\n",
                        current_token->Renglon,
                        current_token->Columna);
                exit(EXIT_FAILURE);
            }
        }
        else
        {
            node = crearNodoAST(
                AST_LITERAL_FLOTANTE,
                current_token->Renglon,
                current_token->Columna);

            node->valor.valor_numero =
                strtod(current_token->Lexema, NULL);
        }

        break;

    case CAD:
        match(CAD, NULL);

        node = crearNodoAST(
            AST_LITERAL_CADENA,
            current_token->Renglon,
            current_token->Columna);

        node->valor.valor_cadena =
            strdup(current_token->Lexema);

        break;

    case ESPECIAL:
    case OPAR:
    case OPLOG:
        if (current_token->TipoToken == OPLOG &&
            strcmp(current_token->Lexema, "!") == 0)
        {
            consumirToken();
            node = crearNodoAST(AST_NOT_EXPR, current_token->Renglon, current_token->Columna);
            node->hijo_izq = parseFactor();
        }
        else if (strcmp(current_token->Lexema, "~") == 0)
        {
            match(OPAR, "~");
            node = crearNodoAST(AST_BIT_NOT_EXPR, current_token->Renglon, current_token->Columna);
            node->hijo_izq = parseFactor();
        }
        else if (strcmp(current_token->Lexema, "-") == 0)
        {
            match(current_token->TipoToken, "-");

            if (peekToken() &&
                peekToken()->TipoToken == NUM &&
                strcmp(peekToken()->Lexema, "9223372036854775808") == 0)
            {
                struct Token *min_token = consumirToken();

                node = crearNodoAST(
                    AST_LITERAL_ENTERO,
                    min_token->Renglon,
                    min_token->Columna);

                node->valor.valor_entero = INT64_MIN;
                break;
            }

            ASTNode *neg_expr = parseFactor();

            if (neg_expr == NULL)
            {
                fprintf(stderr,
                        "Error de sintaxis en (R%d, C%d): se esperaba una expresión después de '-'.\n",
                        current_token->Renglon,
                        current_token->Columna);
                exit(EXIT_FAILURE);
            }

            node = crearNodoAST(
                AST_NEGACION_UNARIA_EXPR,
                current_token->Renglon,
                current_token->Columna);

            node->hijo_izq = neg_expr;
        }
        else if (strcmp(current_token->Lexema, "(") == 0)
        {
            match(ESPECIAL, "(");

            node = parseExpresion();

            match(ESPECIAL, ")");

            if (node == NULL)
            {
                fprintf(stderr,
                        "Error de sintaxis en (R%d, C%d): expresión vacía dentro de paréntesis.\n",
                        current_token->Renglon,
                        current_token->Columna);
                exit(EXIT_FAILURE);
            }
        }
        else
        {
            fprintf(stderr,
                    "Error de sintaxis en (R%d, C%d): token inesperado '%s'.\n",
                    current_token->Renglon,
                    current_token->Columna,
                    current_token->Lexema);
            exit(EXIT_FAILURE);
        }

        break;

    case PalRes:
        if (strcmp(current_token->Lexema, "Nuevo") == 0)
        {
            consumirToken();
            match(ESPECIAL, "(");
            struct Token *class_token = peekToken();
            match(ID, NULL);
            node = crearNodoAST(AST_NUEVO, current_token->Renglon, current_token->Columna);
            node->tipo_nombre = strdup(class_token->Lexema);
            ASTNode *argument_tail = NULL;
            if (peekToken() && strcmp(peekToken()->Lexema, ",") == 0)
                consumirToken();
            while (peekToken() && strcmp(peekToken()->Lexema, ")") != 0)
            {
                ASTNode *argument = parseExpresion();
                if (!node->parametros)
                    node->parametros = argument;
                else
                    argument_tail->siguiente_hermano = argument;
                argument_tail = argument;
                while (argument_tail->siguiente_hermano)
                    argument_tail = argument_tail->siguiente_hermano;
                if (peekToken() && strcmp(peekToken()->Lexema, ",") == 0)
                    consumirToken();
                else
                    break;
            }
            match(ESPECIAL, ")");
        }
        else if (current_token->tipoDato == BOOL)
        {
            node = crearNodoAST(
                AST_LITERAL_BOOLEANO,
                current_token->Renglon,
                current_token->Columna);

            if (strcmp(current_token->Lexema, "Verdadero") == 0)
                node->valor.valor_booleano = 1;
            else
                node->valor.valor_booleano = 0;

            node->resolved_type = BOOL;

            consumirToken();
        }
        else
        {
            fprintf(stderr,
                    "Error de sintaxis en (R%d, C%d): palabra reservada inesperada '%s'.\n",
                    current_token->Renglon,
                    current_token->Columna,
                    current_token->Lexema);
            exit(EXIT_FAILURE);
        }

        break;

    default:
        fprintf(stderr,
                "Error de sintaxis en (R%d, C%d): tipo de token inesperado %d (Lexema: '%s').\n",
                current_token->Renglon,
                current_token->Columna,
                current_token->TipoToken,
                current_token->Lexema);
        exit(EXIT_FAILURE);
    }

    return node;
}

ASTNode *parseSentenciaCondicional(void)
{
    struct Token *si_token = consumirToken();
    int renglon = si_token->Renglon;
    int columna = si_token->Columna;

    ASTNode *if_node = crearNodoAST(AST_SI_STMT, renglon, columna);

    match(ESPECIAL, "(");
    ASTNode *condition_expr = parseExpresion();
    if (condition_expr == NULL)
    {
        fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión para la condición 'Si'.\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ESPECIAL, ")");

    match(ESPECIAL, "{");
    ASTNode *then_block = parseBloqueSentencias();
    if (then_block == NULL)
    {
        fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba un bloque de sentencias para el 'Si'.\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ESPECIAL, "}");

    if_node->hijo_izq = condition_expr;
    if_node->hijo_der = then_block;

    ASTNode *current_else_chain_tail = if_node;

    struct Token *peek_next_keyword = peekToken();
    while (peek_next_keyword != NULL && strcmp(peek_next_keyword->Lexema, "Sino") == 0)
    {
        consumirToken();

        peek_next_keyword = peekToken();

        if (peek_next_keyword != NULL && strcmp(peek_next_keyword->Lexema, "Si") == 0)
        {
            consumirToken();

            ASTNode *else_if_wrapper_node = crearNodoAST(AST_SINO_STMT, peek_next_keyword->Renglon, peek_next_keyword->Columna);
            current_else_chain_tail->siguiente_hermano = else_if_wrapper_node;
            current_else_chain_tail = else_if_wrapper_node;

            ASTNode *nested_if_node = crearNodoAST(AST_SI_STMT, peek_next_keyword->Renglon, peek_next_keyword->Columna);
            else_if_wrapper_node->hijo_izq = nested_if_node;
            else_if_wrapper_node->hijo_der = NULL;

            match(ESPECIAL, "(");
            ASTNode *else_if_condition = parseExpresion();
            if (else_if_condition == NULL)
            {
                fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión para la condición 'Sino Si'.\n",
                        peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
                exit(EXIT_FAILURE);
            }
            match(ESPECIAL, ")");

            match(ESPECIAL, "{");
            ASTNode *else_if_block = parseBloqueSentencias();
            if (else_if_block == NULL)
            {
                fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba un bloque de sentencias para el 'Sino Si'.\n",
                        peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
                exit(EXIT_FAILURE);
            }
            match(ESPECIAL, "}");

            nested_if_node->hijo_izq = else_if_condition;
            nested_if_node->hijo_der = else_if_block;

            peek_next_keyword = peekToken();
        }
        else
        {

            ASTNode *else_node = crearNodoAST(AST_SINO_STMT, peek_next_keyword->Renglon, peek_next_keyword->Columna);
            current_else_chain_tail->siguiente_hermano = else_node;
            current_else_chain_tail = else_node;

            match(ESPECIAL, "{");
            ASTNode *else_block = parseBloqueSentencias();
            if (else_block == NULL)
            {
                fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba un bloque de sentencias después de 'Sino'.\n",
                        peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
                exit(EXIT_FAILURE);
            }
            match(ESPECIAL, "}");

            else_node->hijo_izq = else_block;
            else_node->hijo_der = NULL;

            break;
        }
    }

    return if_node;
}
ASTNode *parseSentenciaBucleMientras(void)
{
    struct Token *mientras_token = consumirToken();
    int renglon = mientras_token->Renglon;
    int columna = mientras_token->Columna;

    match(ESPECIAL, "(");
    ASTNode *condition_expr = parseExpresion();
    if (condition_expr == NULL)
    {
        fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una expresión booleana para la condición 'Mientras'.\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ESPECIAL, ")");

    match(ESPECIAL, "{");

    ASTNode *body_block = parseBloqueSentencias();
    if (body_block == NULL)
    {
        fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba un bloque de sentencias para el cuerpo del bucle 'Mientras'.\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }

    match(ESPECIAL, "}");

    ASTNode *mientras_node = crearNodoAST(AST_MIENTRAS_STMT, renglon, columna);
    mientras_node->hijo_izq = condition_expr;
    mientras_node->hijo_der = body_block;

    return mientras_node;
}
ASTNode *parseSentenciaBuclePara(void)
{
    struct Token *para_token = consumirToken();
    int renglon = para_token->Renglon;
    int columna = para_token->Columna;

    ASTNode *for_node = crearNodoAST(AST_PARA_STMT, renglon, columna);

    match(ESPECIAL, "(");

    ASTNode *init_stmt = NULL;
    struct Token *peek_init = peekToken();
    if (peek_init != NULL && !(peek_init->TipoToken == ESPECIAL && strcmp(peek_init->Lexema, ";") == 0))
    {
        if (peek_init->TipoToken == PalRes && (strcmp(peek_init->Lexema, "Entero") == 0 ||
                                               strcmp(peek_init->Lexema, "Flotante") == 0 ||
                                               strcmp(peek_init->Lexema, "Cadena") == 0 ||
                                               strcmp(peek_init->Lexema, "Caracter") == 0 ||
                                               strcmp(peek_init->Lexema, "Booleano") == 0))
        {
            init_stmt = parseDeclaracion();
        }
        else if (peek_init->TipoToken == ID)
        {
            init_stmt = parseAsignacion();
        }
        else
        {
            fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba una declaración o asignación en la inicialización de 'Para'.\n",
                    peek_init->Renglon, peek_init->Columna);
            exit(EXIT_FAILURE);
        }
    }
    match(ESPECIAL, ";");

    ASTNode *condition_expr = NULL;
    struct Token *peek_cond = peekToken();
    if (peek_cond != NULL && !(peek_cond->TipoToken == ESPECIAL && strcmp(peek_cond->Lexema, ";") == 0))
    {
        condition_expr = parseExpresion();
    }
    match(ESPECIAL, ";");

    ASTNode *increment_stmt = NULL;
    struct Token *peek_inc = peekToken();
    if (peek_inc != NULL && !(peek_inc->TipoToken == ESPECIAL && strcmp(peek_inc->Lexema, ")") == 0))
    {
        increment_stmt = parseUpdateStatement();
    }

    match(ESPECIAL, ")");

    ASTNode *for_params_node = crearNodoAST(AST_PARA_PARAMS, renglon, columna);

    ASTNode *current_param_link = NULL;

    if (init_stmt != NULL)
    {
        for_params_node->hijo_izq = init_stmt;
        current_param_link = init_stmt;
    }

    if (condition_expr != NULL)
    {
        if (current_param_link != NULL)
        {
            current_param_link->siguiente_hermano = condition_expr;
        }
        else
        {
            for_params_node->hijo_izq = condition_expr;
        }
        current_param_link = condition_expr;
    }

    if (increment_stmt != NULL)
    {
        if (current_param_link != NULL)
        {
            current_param_link->siguiente_hermano = increment_stmt;
        }
        else
        {
            for_params_node->hijo_izq = increment_stmt;
        }
    }

    match(ESPECIAL, "{");
    ASTNode *loop_block = parseBloqueSentencias();
    if (loop_block == NULL)
    {
        fprintf(stderr, "Error de sintaxis (R%d, C%d): Se esperaba un bloque de sentencias para el bucle 'Para'.\n",
                peekToken() ? peekToken()->Renglon : renglon, peekToken() ? peekToken()->Columna : columna);
        exit(EXIT_FAILURE);
    }
    match(ESPECIAL, "}");

    for_node->hijo_izq = for_params_node;
    for_node->hijo_der = loop_block;

    return for_node;
}
const char *ASTNodeTypeNames[] = {
    "AST_PROGRAMA",
    "AST_LISTA_SENTENCIAS",
    "AST_DECLARACION_VAR",
    "AST_DECLARACION_CONSTANTE",
    "AST_ASIGNACION_STMT",
    "AST_MOSTRAR_STMT",
    "AST_LEER_STMT",
    "AST_BLOQUE",
    "AST_SI_STMT",
    "AST_SINO_STMT",
    "AST_MIENTRAS_STMT",
    "AST_PARA_STMT",
    "AST_FOR_PARAMS",
    "AST_CONTINUAR_STMT",
    "AST_ROMPER_STMT",
    "AST_OR_EXPR",
    "AST_AND_EXPR",
    "AST_NOT_EXPR",
    "AST_IGUAL_EXPR",
    "AST_DISTINTO_EXPR",
    "AST_MENOR_EXPR",
    "AST_MAYOR_EXPR",
    "AST_MENOR_IGUAL_EXPR",
    "AST_MAYOR_IGUAL_EXPR",
    "AST_SUMA_EXPR",
    "AST_RESTA_EXPR",
    "AST_MULT_EXPR",
    "AST_DIV_EXPR",
    "AST_MOD_EXPR",
    "AST_NEGACION_UNARIA_EXPR",
    "AST_IDENTIFICADOR",
    "AST_LITERAL_ENTERO",
    "AST_LITERAL_FLOTANTE",
    "AST_LITERAL_CADENA",
    "AST_LITERAL_BOOLEANO"};

const char *DataTypeNames[] = {
    "Entero", "Cadena", "Caracter", "Flotante", "Booleano", "Otro"};

void imprimir_ast(ASTNode *node, int indent_level)
{
    if (node == NULL)
        return;

    for (int i = 0; i < indent_level; i++)
        printf("  ");

    if (node->type >= 0 && node->type < sizeof(ASTNodeTypeNames) / sizeof(ASTNodeTypeNames[0]))
    {
        printf("%s", ASTNodeTypeNames[node->type]);
    }
    else
    {
        printf("Tipo: %d", node->type);
    }

    switch (node->type)
    {
    case AST_DECLARACION_CONST:
    case AST_DECLARACION_VAR:
        if (node->declared_type_info >= 0 && node->declared_type_info < sizeof(DataTypeNames) / sizeof(DataTypeNames[0]))
        {
            printf(" (%s)", DataTypeNames[node->declared_type_info]);
        }
        else
        {
            printf(" (Tipo de dato desconocido: %d)", node->declared_type_info);
        }
        break;

    case AST_IDENTIFICADOR:
        printf(" (ID: %s)", node->valor.nombre_id);
        break;
    case AST_LITERAL_ENTERO:
        printf(" (Valor: %lld)", (long long)node->valor.valor_entero);
        break;
    case AST_LITERAL_FLOTANTE:
        printf(" (Valor: %.6f)", node->valor.valor_numero);
        break;
    case AST_LITERAL_CADENA:
        printf(" (Cadena: \"%s\")", node->valor.valor_cadena);
        break;

    case AST_LITERAL_BOOLEANO:
        printf(" (Cadena: \"%d\")", node->valor.valor_booleano);
        break;
    default:
        break;
    }
    printf(" (R%d, C%d)\n", node->renglon, node->columna);

    imprimir_ast(node->hijo_izq, indent_level + 1);
    imprimir_ast(node->hijo_der, indent_level + 1);
    imprimir_ast(node->siguiente_hermano, indent_level);
}