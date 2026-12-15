# Manual del compilador Mx

Esta guía recorre lo que ocurre desde que se entrega un archivo `.mx` hasta
que se obtiene y, normalmente, se ejecuta un programa. Está pensada para
leerla junto al código fuente del compilador.

## 1. La idea general

El compilador transforma el programa por etapas. Cada una recibe una
representación y produce otra más cercana a la máquina:

```text
programa.mx
  -> caracteres y tokens
  -> AST (árbol sintáctico)
  -> AST validado y tabla de símbolos
  -> IR (cuádruplas)
  -> IR optimizado
  -> ensamblador NASM x86-64
  -> objeto (.o o .obj)
  -> ejecutable enlazado con el runtime
```

El código que coordina este flujo está en `src/main.c`. Las etapas principales
son el lexer (`src/lexer/lexer.c` y `src/utils/file.c`), el parser
(`src/parser/parser.c`), el análisis semántico (`src/semantic/semantic.c`), la
tabla de símbolos (`src/symbols/symbols.c`) y el generador (`src/codegen/codegen.c`).
Las funciones nativas de archivos, red, HTTP, excepciones y depuración viven en
`runtime/mx_runtime.c`.

## 2. Compilar y ejecutar

Primero se construye el compilador:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

También se puede usar `./build.sh` o, en Windows, `./build.ps1`.
El ejecutable del compilador queda normalmente en `build/bin/compilador`. Su
forma de uso es:

```text
compilador archivo.mx [nombre_salida] [opciones]
```

Ejemplos:

```sh
./build/bin/compilador tests/ejemplo1.mx saludo -no-run
./build/bin/compilador tests/ejemplo1.mx saludo -asm
./build/bin/compilador tests/ejemplo1.mx saludo -debug
./run_tests.sh
```

Opciones disponibles:

| Opción | Efecto |
|---|---|
| `-no-run` | Genera y enlaza el ejecutable, pero no lo ejecuta. |
| `-asm` | Conserva el `.asm` generado después de compilar. |
| `-debug` | Muestra AST, tabla de símbolos, IR y ensamblador. |
| `-debugger` | Inserta pausas interactivas por sentencia. |
| `--diagnostics=json` | Valida lexer, parser y semántica y emite diagnósticos JSON; no genera un ejecutable. |
| `--help`, `--version` | Muestra ayuda o versión. |

Si se omite el nombre de salida, el valor predeterminado es `program`. Sin
`-no-run`, el compilador ejecuta el binario que acaba de construir. En
Windows el ejecutable lleva la extensión `.exe`.

## 3. Ejemplo que seguiremos

Usaremos este programa pequeño para ver cómo cambian sus datos en cada fase:

```mx
Entero base = 10;
Entero doble = base * 2;

Si (doble > 15) {
    Mostrar("doble = ", doble, "\n");
}
```

El resultado esperado es `doble = 20`. El punto de la explicación no es la
aritmética: es observar que el compilador no traduce el texto directamente a
una instrucción de CPU. Primero identifica sus partes, comprende su estructura,
valida sus tipos y crea representaciones intermedias.

## 4. Fase 0: argumentos y preparación

`main()` en `src/main.c` realiza, en orden, estas tareas:

1. Interpreta el archivo fuente, el nombre de salida y las opciones.
2. Abre el archivo `.mx`.
3. Busca un `.env` junto al fuente y carga sus variables de entorno.
4. Ejecuta lexer y parser.
5. Expande las importaciones.
6. Ejecuta el análisis semántico.
7. Genera IR y ensamblador, ensambla y enlaza.
8. Ejecuta el resultado salvo que se haya indicado `-no-run`.

Los diagnósticos del compilador se escriben en `stderr`; el modo JSON reserva
`stdout` para el objeto de diagnósticos.

## 5. Fase 1: análisis léxico

El lexer lee caracteres del archivo y los agrupa en **tokens**. Un token es una
unidad como una palabra reservada, un identificador, un número, una cadena o
un operador. Por ejemplo, la primera línea del ejemplo produce una secuencia
conceptualmente parecida a:

```text
PalRes("Entero")  ID("base")  OPASIGN("=")  NUM("10")  ESPECIAL(";")
```

El proyecto guarda los tokens en nodos enlazados (`struct nodo` y `struct
Token`, definidos en `src/include/types.h`). Cada token incluye lexema, tipo y
posición de línea/columna. Las rutinas `EsID`, `EsNum`, `EsCadena` y `EsSimbolo`
reconocen los grupos principales.

En esta fase se detectan problemas de escritura que impiden formar tokens
válidos, como una cadena sin cierre o un número mal formado. Todavía no se sabe
si una variable está declarada ni si una operación tiene tipos compatibles.

## 6. Fase 2: análisis sintáctico y AST

El parser consume los tokens y construye un **AST** (Abstract Syntax Tree o
árbol sintáctico abstracto). El AST conserva la estructura del programa, no
cada carácter ni cada separador.

El tipo `ASTNode` está definido en `src/include/parser.h`. Sus enlaces
principales son `hijo_izq`, `hijo_der` y `siguiente_hermano`. Dependiendo del
tipo de nodo, los campos también guardan literales, nombre de variable, tipo,
parámetros y posición original.

Una forma simplificada del AST del ejemplo sería:

```text
Programa
├── Declaración Entero base = 10
├── Declaración Entero doble
│   └── Multiplicación
│       ├── Identificador base
│       └── Literal 2
└── Si
    ├── Mayor que
    │   ├── Identificador doble
    │   └── Literal 15
    └── Bloque
        └── Mostrar("doble = ", doble, "\n")
```

El parser es descendente recursivo: funciones como `parseSentenciaODeclaracion`
y `parseExpresion` llaman otras funciones para reconocer las reglas del
lenguaje. La precedencia de expresiones está distribuida entre esas funciones.
De menor a mayor, el orden general es:

```text
ternario
||
&&
bitwise |, ^, &
comparaciones ==, !=, <, >, <=, >=
desplazamientos <<, >>
+ y -
*, / y %
operadores unarios y expresiones primarias
```

Los paréntesis pueden cambiar el orden de evaluación. Por ejemplo, en
`a + b * c`, el parser construye primero la multiplicación y después la suma.

## 7. Importaciones

Después de parsear el archivo principal, `expand_imports()` en `src/main.c`
reemplaza cada nodo `Importar` por las declaraciones del archivo importado.
Las rutas relativas se resuelven desde el archivo que contiene la importación.
La expansión detecta ciclos y limita la profundidad a 64 archivos.

Las bibliotecas importadas se incorporan al mismo AST lógico antes del
análisis semántico. Por eso sus funciones y tipos pueden resolverse como parte
del programa completo.

## 8. Fase 3: análisis semántico y símbolos

El análisis semántico recorre el AST y comprueba que la estructura tenga
sentido según las reglas del lenguaje. `realizar_analisis_semantico()` crea la
tabla global, agrega símbolos predefinidos y visita el AST.

Algunos ejemplos de comprobaciones son:

- que una variable o función exista antes de usarla;
- que los operandos sean compatibles con la operación;
- que una asignación respete los tipos;
- que los accesos a miembros respeten visibilidad;
- que los índices de arrays sean enteros.

La tabla de símbolos es jerárquica. Cada `TablaSimbolos` tiene un padre,
ámbitos hijos y 100 cubetas hash; cada `EntradaSimbolo` conserva nombre, tipo,
información de constante y, cuando aplica, tipo personalizado. Las búsquedas
pueden limitarse al ámbito actual o continuar por los padres.

Los ámbitos permiten que el mismo nombre tenga significados separados dentro
de bloques distintos y que una función encuentre símbolos visibles desde sus
ámbitos superiores. Si se producen errores semánticos, se reportan y el
compilador no continúa a la generación del ejecutable.

## 9. Fase 4: generación de IR

IR significa **Intermediate Representation**, una representación intermedia
entre el AST y el ensamblador. En este proyecto cada instrucción es una
`Quadruple` con cuatro campos:

```c
typedef struct {
    IROperation op;
    char *arg1;
    char *arg2;
    char *result;
} Quadruple;
```

Para el ejemplo, la idea de las cuádruplas es aproximadamente:

```text
ASSIGN  10       -> base
MUL     base, 2  -> t0
ASSIGN  t0       -> doble
GT      doble,15 -> t1
IF_FALSE_GOTO t1 -> L_fin
PRINT   "doble = "
PRINT   doble
PRINT   "\n"
LABEL   L_fin
```

Es una representación ilustrativa: el IR real también incluye operaciones
para arrays, objetos, llamadas nativas, funciones, excepciones, depuración y
división por cero. Los temporales tienen nombres como `t0`, `s0` y `f0`; las
etiquetas de control usan nombres como `L0`.

Una expresión compleja se descompone en operaciones pequeñas. Los bloques
condicionales y los bucles se convierten en etiquetas y saltos. El backend
puede así procesar tanto una sentencia simple como el cuerpo de un bucle usando
la misma estructura de instrucciones.

### Funciones y recursión

El backend compacto expande funciones no recursivas en el punto de llamada.
Las funciones recursivas necesitan conservar una invocación por llamada: para
ellas se generan `IR_FUNCTION_BEGIN`, `IR_CALL` e `IR_FUNCTION_END`, con un
marco de pila independiente. La emisión compartida de llamadas calcula el
padding, los argumentos y, en Win64, el shadow space.

## 10. Fase 5: optimización del IR

`optimize_ir_code()` repite pasadas mientras haya cambios, con un máximo de 32
pasadas. Entre las transformaciones presentes están:

- eliminar asignaciones cuyo origen y destino son el mismo;
- plegar expresiones constantes;
- simplificar algunas expresiones algebraicas;
- borrar instrucciones inalcanzables;
- quitar saltos redundantes y etiquetas no referenciadas;
- compactar el arreglo de cuádruplas después de eliminar instrucciones.

Ejemplo conceptual: si una operación tiene dos operandos conocidos en tiempo
de compilación, puede reemplazarse por su resultado constante. La optimización
se hace sobre IR, antes de emitir instrucciones x86-64.

## 11. Fase 6: generación de ensamblador

`generate_asm()` recorre el IR optimizado y escribe sintaxis NASM x86-64. El
archivo empieza declarando modo de 64 bits y separa datos, almacenamiento sin
inicializar y código ejecutable:

- **datos**: formatos de impresión, literales y constantes;
- **BSS**: variables y temporales que necesitan almacenamiento;
- **texto**: `main`, bloques y funciones generadas.

Cada operación IR se traduce a una secuencia concreta. Por ejemplo, una suma
entera carga los operandos en registros, ejecuta `add` y guarda el resultado;
un salto condicional se convierte en comparación y salto a una etiqueta.
Las variables globales se direccionan de forma relativa cuando corresponde.

### Diferencias de plataforma

La selección de formato se hace según el sistema para el que se compiló el
propio compilador:

| Sistema anfitrión | Formato NASM | Secciones principales |
|---|---|---|
| Linux | `elf64` | `.data`, `.bss`, `.text` |
| macOS | `macho64` | `__DATA`, `__TEXT` |
| Windows | `win64` | `.data`, `.bss`, `.text` |

Linux y macOS x86-64 siguen la ABI System V; Windows usa la ABI x64 de
Microsoft. El código generado ajusta la alineación de pila y el espacio de
llamada de Windows. Los nombres de símbolos C externos llevan prefijo `_` en
macOS, cuando el formato lo requiere.

El backend produce x86-64. En Apple Silicon el proyecto enlaza binarios
x86-64; para ejecutarlos se requiere Rosetta 2. No hay una opción de línea de
comandos para generar desde macOS un ejecutable Windows o Linux: cada formato
requiere construir y probar el flujo en su plataforma/toolchain objetivo.

## 12. Ensamblado, enlace y runtime

El ensamblador NASM convierte el `.asm` en un objeto: `.o` en Linux/macOS o
`.obj` en Windows. Después, `link_executable()` invoca el toolchain del host y
enlaza el objeto con `runtime/mx_runtime.c` y las bibliotecas necesarias, como
la matemática y, de forma opcional, OpenSSL.

El runtime implementa funciones nativas que el ensamblador generado llama:

- entrada y salida;
- cadenas y matemáticas;
- archivos;
- sockets TCP/UDP y solicitudes HTTP;
- TLS cuando OpenSSL está disponible;
- excepciones y mensaje del último error;
- pasos del depurador.

No todas las funciones del runtime se enlazan como dependencias por separado:
el generador detecta qué operaciones nativas usa el IR y emite las referencias
externas que necesita el programa.

## 13. Errores y depuración

Los errores pueden aparecer en distintas etapas:

| Etapa | Ejemplo |
|---|---|
| Lexer | Literal o número inválido. |
| Parser | Falta una expresión, delimitador o bloque. |
| Semántica | Variable no declarada o tipos incompatibles. |
| NASM | Ensamblador generado inválido. |
| Linker | Falta una biblioteca o símbolo externo. |
| Runtime | Error de archivo/red o excepción no capturada. |

Para observar representaciones intermedias:

```sh
./build/bin/compilador tests/ejemplo1.mx salida -debug -no-run
```

La salida de depuración permite comparar el AST, la tabla de símbolos, el IR y
el ensamblador. Para inspeccionar el `.asm` como archivo:

```sh
./build/bin/compilador tests/ejemplo1.mx salida -asm -no-run
```

El depurador interactivo se activa con `-debugger`. Pausa en puntos de
sentencia y acepta `s` para avanzar, `c` para continuar, `b LINEA` para añadir
un breakpoint y `q` para salir.

Las excepciones del lenguaje se expresan con `Intentar`, `Capturar` y `Lanzar`.
Una excepción no capturada termina el programa con error y el runtime imprime
el mensaje y la traza disponible: macOS/Linux intentan mostrar símbolos; en
Windows se muestran direcciones de retorno.

## 14. Cómo leer el código C

| Archivo | Qué buscar |
|---|---|
| `src/main.c` | Opciones, orden de las fases, imports, NASM, linker y ejecución. |
| `src/utils/file.c` | Lectura del fuente y entrada al análisis léxico. |
| `src/lexer/lexer.c` | Reconocimiento de identificadores, números, cadenas y símbolos. |
| `src/parser/parser.c` | Reglas de sintaxis y construcción de nodos AST. |
| `src/include/parser.h` | Tipos de nodo y estructura `ASTNode`. |
| `src/semantic/semantic.c` | Visita del AST, tipos y reglas semánticas. |
| `src/symbols/symbols.c` | Hash, ámbitos, inserción y búsqueda de nombres. |
| `src/codegen/codegen.c` | AST a IR, optimización de IR y emisión de NASM. |
| `src/include/codegen.h` | Operaciones IR y estructura de cuádrupla. |
| `runtime/mx_runtime.c` | Implementación C de funciones nativas. |

Un recorrido útil para aprender es seguir `main()` hacia `parse_source_file()`,
`realizar_analisis_semantico()`, `generar_codigo_intermedio()`,
`optimize_ir_code()` y `generate_asm()`.

## 15. Límites que conviene conocer

- El backend es x86-64, no ARM64 nativo.
- `Cadena` usa buffers de tamaño fijo de 256 bytes, incluido el terminador
  nulo. No es una cadena dinámica. Algunas rutas de copia aún no limitan la
  longitud, por lo que contenidos mayores de 255 bytes pueden corromper memoria.
- Los accesos a arrays no generan actualmente comprobaciones de rango; un
  índice fuera de los límites puede acceder a memoria ajena al array.
- El compilador no es un sandbox. Por defecto ejecuta el programa generado,
  cuyas operaciones de archivos y red usan los permisos del usuario. `-no-run`
  evita esa ejecución automática, pero no aísla los procesos del ensamblador o
  linker.
- Se carga automáticamente el `.env` junto al fuente y sus variables se
  heredan por las herramientas invocadas durante el build. No compiles
  directorios no confiables sin aislamiento, aunque uses `-no-run`.
- La suite local valida el host disponible; soporte declarado para otro sistema
  debe confirmarse construyendo y ejecutando la suite en ese sistema.

## 16. Resumen mental

Cuando algo falla, pregunta primero **en qué representación** aparece el
problema:

1. ¿El lexer produjo los tokens correctos?
2. ¿El parser construyó la forma esperada del AST?
3. ¿La tabla de símbolos y los tipos son correctos?
4. ¿El IR expresa los cálculos y saltos correctos?
5. ¿La optimización conserva ese IR?
6. ¿El NASM refleja el IR y la ABI del sistema?
7. ¿El objeto enlaza el runtime y las bibliotecas adecuadas?
8. ¿El ejecutable recibe los datos esperados?

Separar el problema por etapa es la forma más rápida de entender y depurar un
compilador de varias fases.