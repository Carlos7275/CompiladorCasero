#!/bin/bash

# ========================================
# Script de Validación Integral del Compilador
# Compila y ejecuta todos los programas de ejemplo
# Proporciona entrada automática para programas interactivos
# ========================================

COMPILADOR="./build/bin/compilador"
TESTS_DIR="tests"
PASSED=0
FAILED=0
TOTAL=0

# Colores para output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

echo -e "${BLUE}=====================================${NC}"
echo -e "${BLUE}VALIDACION INTEGRAL DEL COMPILADOR${NC}"
echo -e "${BLUE}Versión 1.0 - Suite de Pruebas${NC}"
echo -e "${BLUE}=====================================${NC}\n"

# Reconstruir siempre para evitar ejecutar un compilador desactualizado.
if ! cmake -S . -B build -DCMAKE_BUILD_TYPE=Release; then
    echo -e "${RED}ERROR: No se pudo configurar el compilador.${NC}" >&2
    exit 1
fi
if ! cmake --build build --config Release; then
    echo -e "${RED}ERROR: No se pudo compilar el compilador.${NC}" >&2
    exit 1
fi
if [ ! -f "$COMPILADOR" ]; then
    echo -e "${RED}ERROR: Compilador no encontrado en $COMPILADOR${NC}" >&2
    exit 1
fi

# Función para ejecutar un programa con entrada automática si es necesario
run_with_input() {
    local binary=$1
    local filename=$2
    local test_input

    case "$filename" in
        adivinanza) test_input='42\n' ;;
        palindromo) test_input='hola\n' ;;
        calculadora) test_input='10\n5\n' ;;
        condicionales) test_input='25\n' ;;
        ejemplo1) test_input='Carlos\n30\n70.5\n' ;;
        fibonacci) test_input='10\n' ;;
        memoria_extensa) test_input='12345\n19.55\n1\ntexto con espacios\n' ;;
        paridad) test_input='7\n' ;;
        programa) test_input='5\n' ;;
        suma) test_input='5\n' ;;
        tablas) test_input='5\n' ;;
        temperatura) test_input='10\n2\n' ;;
        *) "$binary" 2>&1; return $? ;;
    esac

    if [ "$filename" = "memoria_extensa" ]; then
        printf '%b' "$test_input" | MX_STRESS_ENV="stress-activo" "$binary" 2>&1
    else
        printf '%b' "$test_input" | "$binary" 2>&1
    fi
    return $?
}

# Iterar sobre todos los archivos .mx en el directorio de tests
for test_file in "$TESTS_DIR"/*.mx; do
    if [ ! -f "$test_file" ]; then
        continue
    fi
    
    TOTAL=$((TOTAL + 1))
    filename=$(basename "$test_file" .mx)
    
    echo -e "${YELLOW}─────────────────────────────────────${NC}"
    echo -e "${BLUE}Prueba $TOTAL: $filename${NC}"
    echo -e "${YELLOW}─────────────────────────────────────${NC}"
    
    # Compilar el programa
    output_binary="/tmp/compilador_test_${filename}"
    compile_output=$("$COMPILADOR" "$test_file" "$output_binary" -no-run 2>&1)
    compile_status=$?
    
    if [ $compile_status -ne 0 ]; then
        echo -e "${RED}✗ Error de compilación:${NC}"
        echo "$compile_output" | head -20
        FAILED=$((FAILED + 1))
        echo ""
        continue
    fi
    
    echo -e "${GREEN}✓ Compilación exitosa${NC}"
    
    # Ejecutar el programa con entrada automática si es necesario
    if [ -f "$output_binary" ]; then
        echo -e "${BLUE}Output:${NC}"
        echo "─────────────────────────────────────"
        execution_output=$(run_with_input "$output_binary" "$filename" 2>&1)
        execution_status=$?
        printf '%s\n' "$execution_output" | head -50
        echo "─────────────────────────────────────"
        
        if [ $execution_status -eq 0 ]; then
            echo -e "${GREEN}✓ Ejecución exitosa${NC}"
            PASSED=$((PASSED + 1))
        else
            echo -e "${RED}✗ Error de ejecución (código: $execution_status)${NC}"
            FAILED=$((FAILED + 1))
        fi
        
        # Limpiar
        rm -f "$output_binary" "${output_binary}.asm" "${output_binary}.o" "${output_binary}.obj"
    else
        echo -e "${RED}✗ Ejecutable no generado${NC}"
        FAILED=$((FAILED + 1))
    fi
    
    echo ""
done

# Resumen final
echo -e "${BLUE}=====================================${NC}"
echo -e "${BLUE}RESUMEN DE RESULTADOS${NC}"
echo -e "${BLUE}=====================================${NC}"
echo -e "Total de pruebas:    ${YELLOW}$TOTAL${NC}"
echo -e "Exitosas:            ${GREEN}$PASSED${NC}"
echo -e "Fallidas:            ${RED}$FAILED${NC}"

if [ $FAILED -eq 0 ]; then
    echo -e "\n${GREEN}✓ TODAS LAS PRUEBAS PASARON CORRECTAMENTE${NC}"
    exit 0
else
    echo -e "\n${RED}✗ Algunas pruebas fallaron${NC}"
    exit 1
fi
