[English](audit.md) | **Español**

# Auditoría del driver Firebird ODBC

**Listas y metadatos ODBC (#8 y #48).** El [registro de 550 casos](../../evidence/2026-12-20/data/firebird-matrix-typeinfo-lists.json) corresponde a ff626c1 en Windows x64. Firebird 3.0.14 pasó 543 con siete exclusiones de 4+. Firebird 4.0.7 y 5.0.4 pasaron los 550. Se conservaron todos los resultados positivos previos. Los cinco casos nuevos verifican listas, almacenamiento de transacciones y SQLGetTypeInfo. Se retiró el bloque inactivo de clearResults y se simplificaron los identificadores de esquema. Los [PR #323](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/323) y [#324](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/324) se probaron por separado con casos dirigidos en los tres motores. Quedan pendientes Linux, sanitizadores y pruebas con fallos de reserva de memoria simulados.

**Integración del fork.** El [resultado de 545 casos](../../evidence/2026-12-20/data/firebird-matrix-integration.json) combina master ada6f81 con la cadena hasta #70. Firebird 3.0.14 aprobó 538 y omitió siete exclusivos de 4+. Firebird 4.0.7 y 5.0.4 aprobaron los 545. Sin fallos. Los reportes exclusivos del driver 2.x quedan fuera del seguimiento activo. El [PR upstream #322](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/322) corrige un problema de savepoints reproducido sobre el master actual del proyecto padre en los tres motores. Los apartados siguientes conservan el historial.

**[PR #70](https://github.com/jabrugger/firebird-odbc-driver/pull/70) sobre texto Unicode.** Las [ocho pruebas nuevas](../../evidence/2026-12-20/data/firebird-matrix-statement-text.json) cubren las longitudes de entrada, los límites del conversor y la lectura de CHAR en UTF8. En los tres motores SQLGetData devolvía 6 de los 10 bytes esperados. Tras la corrección pasaron 520 de 527 casos en Firebird 3.0.14 y los 527 en 4.0.7 y 5.0.4, sin fallos. Las siete exclusiones requieren 4+. Quedan pendientes Linux, sanitizadores y la conversión inversa.

**[PR #69](https://github.com/jabrugger/firebird-odbc-driver/pull/69) sobre diagnósticos ODBC.** Las [seis pruebas nuevas](../../evidence/2026-12-20/data/firebird-matrix-diagnostics.json) verifican longitudes en bytes y caracteres, salidas opcionales, lecturas repetidas, SQLErrorW y un mensaje UTF8 real. En Windows x64 pasaron 512 de 519 en Firebird 3.0.14 y 519 de 519 en 4.0.7 y 5.0.4. Sin fallos. Las siete exclusiones requieren 4+. Quedan pendientes Linux, sanitizadores y el seguimiento completo de los campos de cabecera.

**[PR #68](https://github.com/jabrugger/firebird-odbc-driver/pull/68) sobre catálogos y SQLPutData.** La [matriz anterior](../../evidence/2026-12-20/data/firebird-matrix-catalog-putdata.json) registra 506 aprobados de 513 en Firebird 3.0.14 y 513 de 513 en 4.0.7 y 5.0.4. Los siete omitidos requieren Firebird 4+. Sin fallos. Los [13 casos nuevos](../../evidence/2026-12-20/data/firebird-matrix-catalog-putdata.json) cubren nombres con apóstrofes, patrones, longitudes explícitas, creación mediante la API del motor y envío de datos en fragmentos. El driver rechaza arrays de parámetros diferidos con HYC00 antes de escribir filas. Quedan pendientes los perfiles sin privilegios administrativos, Linux y sanitizadores.

**Resultado anterior del [PR #67](https://github.com/jabrugger/firebird-odbc-driver/pull/67).** La [matriz anterior](../../evidence/2026-12-20/data/firebird-matrix-connection-safety.json) incluye 500 casos en Windows x64. Firebird 3.0.14 aprobó 493 y omitió siete exclusivos de 4+. Firebird 4.0.7 y 5.0.4 aprobaron los 500. Sin fallos. Las [13 regresiones nuevas](../../evidence/2026-12-20/data/firebird-matrix-connection-safety.json) cubren conexiones, credenciales, conversiones numéricas y estado por fila. Las aplicaciones que reutilizan la cadena de salida deben volver a aportar la contraseña.

**Seguimiento anterior en el [PR #66](https://github.com/jabrugger/firebird-odbc-driver/pull/66).** La [matriz anterior](../../evidence/2026-12-20/data/firebird-matrix-restored.json) registra 480 de 487 casos aprobados en Firebird 3.0.14 y 487 de 487 en 4.0.7 y 5.0.4, sin fallos. Los siete omitidos requieren Firebird 4 o posterior. De las [143 omisiones comunes](../../evidence/2026-12-20/data/firebird-matrix-restored.json), 118 aprobaron con el mismo nombre, 22 se reemplazaron o consolidaron y tres se eliminaron. Se usaron bases embebidas y un servidor local descartable por motor para probar credenciales. Los 23 fallos originales pasaron en los tres motores. El informe siguiente conserva la base de la auditoría.

Fecha: 20 de diciembre de 2026. Checkout: `master`, commit `35fae3e58443396cb0093f725f4df2faf58776f6`.

Publicación posterior: [PR borrador #53](https://github.com/jabrugger/firebird-odbc-driver/pull/53) y [seguimiento #63](https://github.com/jabrugger/firebird-odbc-driver/issues/63). El [índice de GitHub](github.es.md) registra los 10 issues creados y 16 actualizados. El checkout citado arriba identifica el código del driver auditado; los tests y documentos se publicaron en una rama separada.

El código presenta defectos de memoria, corrupción silenciosa de datos y discrepancias importantes con ODBC. Recomiendo resolver primero los errores de buffers, la recuperación tras fallos en lotes y el manejo de rowsets. El resultado de CI actual no acredita ausencia de estos defectos.

**Validación final:** se configuró Firebird 3.0.10 embebido con una base UTF8 aislada. La suite original dio 222 aprobados/166 omitidos/0 fallos. Tras corregir expectativas de tests y ampliar las regresiones ODBC, la misma DLL dio **309 aprobados/158 omitidos/23 fallos (490 casos)**. Estos resultados posteriores y sus seis causas se detallan al final; los 23 fallos permanecen visibles y no se cambió código del driver para conseguir otros resultados.

Se consultaron los **52 issues abiertos del fork** `jabrugger/firebird-odbc-driver` y los **22 del proyecto oficial** `FirebirdSQL/firebird-odbc-driver`. La captura de números, títulos, URLs y fechas está en [2026-12-20_issues.json](../../evidence/2026-12-20/data/issues.json). Un issue abierto no se considera por sí solo evidencia de un defecto vigente: los hallazgos siguientes incluyen inspección del checkout local. No se modificó código del driver ni se publicaron comentarios o issues.

El archivo preexistente `AUDIT_REPORT.md` se conservó. Contiene conclusiones que necesitan corrección; se detallan más abajo. Esta auditoría es una revisión dirigida de rutas críticas, no una certificación exhaustiva ni una demostración de explotabilidad remota.

## Hallazgos priorizados

P0: corregir antes de distribuir otra versión. P1: corregir antes de ampliar uso en producción. P2: completar interoperabilidad y endurecimiento. La prioridad refleja impacto y alcance; no equivale a una puntuación CVSS. Salvo indicación contraria, la evidencia es estática y no una reproducción local.

### 1. P0 — Desbordamientos en el parser de conexión

**Evidencia:** `OdbcConnection.cpp:518-550`. `SQLDriverConnect` usa `name[256]` y `value[256]`, con incrementos de escritura sin límite de capacidad. La lectura de `*p` al detectar una llave tampoco verifica que `p < end` después de omitir espacios. La validación inicial de longitud negativa no previene estos errores.

**Impacto:** corrupción de pila o lectura fuera del rango de entrada antes de establecer conexión. La entrada viene de la aplicación ODBC; una explotación desde otro origen requiere demostrar cómo llega a esta API.

**Corrección:** parser con almacenamiento dinámico, límites explícitos, validación de sintaxis y de cada avance. Cubrir valores largos, longitudes explícitas, valores vacíos, llaves y fin prematuro.

Relacionado: [fork #2](https://github.com/jabrugger/firebird-odbc-driver/issues/2).

### 2. P0 — Texto dinámico interpretado como formato variádico

**Evidencia:** `IscDbc/SQLError.cpp:54-67` y `:179-194` llaman a `vsnprintf` usando `txt` como formato. `IscDbc/IscDbc.h:54-58`, `Attachment.cpp:180` e `IscConnection.cpp:1965` pasan mensajes calculados sin los argumentos variádicos correspondientes. Tener un buffer de destino acotado no vuelve seguro el formato.

**Impacto:** comportamiento indefinido, potencial caída o divulgación de memoria al procesar un error que contenga especificadores de formato. La posibilidad de escrituras depende de la plataforma y del control del mensaje; no se verificó explotación.

**Corrección:** distinguir constructores de texto literal/preformateado de los de formato; pasar mensajes como datos y completar `va_end`. Agregar verificaciones del compilador para formatos cuando corresponda.

Relacionado: [fork #1](https://github.com/jabrugger/firebird-odbc-driver/issues/1).

### 3. P0 — Helpers de cadenas sin capacidad y tamaños negativos

**Evidencia:** `OdbcObject.cpp:275-286` copia `length` bytes y un terminador sin capacidad de destino. `SQLTables` concatena varias entradas en `temp[1024]` (`OdbcStatement.cpp:272-277`). `setString` decrementa `targetSize` antes de comprobarlo (`OdbcObject.cpp:142-159`). `SQLNativeSql` calcula `bufferLength - 1` y lo pasa a `memcpy` con salida no nula incluso si la capacidad es cero (`OdbcConnection.cpp:1043-1053`).

**Impacto:** desbordamiento de pila y escrituras fuera de buffer. Un tamaño negativo termina convertido a un tamaño enorme en las funciones de memoria.

**Corrección:** reemplazar los helpers por operaciones con capacidad explícita, validar longitudes antes de copiar y admitir correctamente consultas de longitud sin salida. La capacidad debe cubrir la suma de todas las entradas, no solamente cada entrada individual.

Relacionado: [fork #36](https://github.com/jabrugger/firebird-odbc-driver/issues/36), [#14](https://github.com/jabrugger/firebird-odbc-driver/issues/14).

### 4. P0 — SQL de catálogos y creación construido sin límites ni escape

**Evidencia:** `IscDbc/IscMetaDataResultSet.cpp:120-145` copia patrones a `nameObj[256]` y los interpola en literales SQL con `sprintf`. No escapa comillas y desconoce la capacidad del SQL de destino. `Attachment::createDatabase` acumula nombre, usuario, contraseña y opciones en `sql[1024]` mediante `sprintf` (`Attachment.cpp:130-169`).

**Impacto:** desbordamientos y alteración de las consultas generadas; patrones legítimos con comillas también fallan. No se demuestra aquí ejecución de sentencias arbitrarias ni evasión de permisos del servidor.

**Corrección:** parametrizar los valores de catálogo; usar un constructor de SQL con capacidad dinámica y validación de identificadores/opciones. Para creación, usar parámetros de la API cuando estén soportados y codificar correctamente los literales restantes.

Relacionado: [fork #4](https://github.com/jabrugger/firebird-odbc-driver/issues/4).

### 5. P1 — Error en un lote deja un puntero colgante y contadores incorrectos

**Evidencia:** `OdbcStatement.cpp:2993-3027` sustituye `headBindOffsetPtr` por la dirección de `bindOffsetPtrTmp`, una variable local. Lo restaura en el retorno normal y en el error de `inputParam`, pero no si `statement->executeStatement()` lanza una excepción. El contador de procesados se actualiza al final y el fallo del servidor no marca el conjunto correspondiente como error.

**Impacto:** reutilizar el statement puede leer memoria de pila caducada, producir una caída o insertar datos incorrectos. El [comentario de upstream #309](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/309#issuecomment-5565514553) reporta también corrupción silenciosa; es evidencia externa, no una ejecución de esta auditoría.

**Corrección:** restauración mediante RAII en todas las salidas, contador por conjunto intentado y estados de error/no procesado coherentes. Reproducir un error intermedio y reutilizar el mismo handle.

Relacionado: [upstream #309](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/309), [fork #35](https://github.com/jabrugger/firebird-odbc-driver/issues/35).

### 6. P1 — KEYSET_SIZE cambia el tamaño de los buffers de filas

**Evidencia:** `OdbcStatement.cpp:3436-3438` agrupa `SQL_ATTR_KEYSET_SIZE` con `SQL_ROWSET_SIZE` y escribe `applicationRowDescriptor->headArraySize`.

**Impacto:** una aplicación puede pedir un tamaño de keyset y recibir muchas más filas por fetch de las que reservó en sus buffers. Es un error de seguridad de memoria además de conformidad.

**Corrección:** mantener atributos independientes y aplicar la semántica de cursores soportada; nunca cambiar el tamaño de rowset mediante KEYSET_SIZE. Verificar que el setter no altera `SQL_ATTR_ROW_ARRAY_SIZE`.

Relacionado: [upstream #307](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/307), [fork #40](https://github.com/jabrugger/firebird-odbc-driver/issues/40). Referencia: [SQLSetStmtAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlsetstmtattr-function).

### 7. P1 — Binding por columnas con offset sobrescribe la misma fila

**Evidencia:** `getSchemaFetchData()` (`OdbcStatement.h:137`) selecciona el camino de binding por filas si existe un offset, incluso con `headBindType == 0`. En ese camino el offset avanza por `rowBindType`, que entonces es cero (`OdbcStatement.cpp:778-793`). La versión para cursor estático repite el patrón.

**Impacto:** las filas del bloque terminan en la misma posición y se pierde información, aunque el contador avance.

**Corrección:** decidir el esquema por tipo de binding; aplicar el offset base en bytes y después el stride correspondiente a cada columna e indicador. Cubrir offsets variables y ambos tipos de cursor.

Relacionado: [upstream #306](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/306). Referencia: [SQLSetStmtAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlsetstmtattr-function).

### 8. P1 — Arrays de parámetros usan BufferLength como stride de tipos fijos

**Evidencia:** `OdbcStatement.cpp:2324-2326` guarda `bufferLength` como tamaño de elemento. `inputParam` calcula el desplazamiento multiplicando por ese tamaño (`:2890-2896`). Para tipos C fijos una aplicación puede pasar cero en BufferLength; los elementos posteriores leen entonces el primero. El offset base también se combina con el índice antes de multiplicar, aunque el offset se expresa en bytes.

**Impacto:** inserciones de datos repetidos o lectura desde direcciones equivocadas.

**Corrección:** derivar el stride del tipo C para datos fijos, conservar la longitud apropiada para datos variables y separar offset base de índice. Verificar arrays con BufferLength cero y offsets no nulos.

Relacionado: [upstream #299](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/299), [fork #24](https://github.com/jabrugger/firebird-odbc-driver/issues/24).

### 9. P1 — SQLPrepare borra los punteros de resultados de rowset

**Evidencia:** `OdbcStatement.cpp:450` reconstruye el IRD. `OdbcDesc::setDefaultImplDesc` borra `headArrayStatusPtr` y `headRowsProcessedPtr` (`OdbcDesc.cpp:88-90`). Son los campos establecidos por `SQL_ATTR_ROW_STATUS_PTR` y `SQL_ATTR_ROWS_FETCHED_PTR`.

**Impacto:** la aplicación desconoce cuántas filas válidas recibió y puede consumir posiciones viejas del último bloque.

**Corrección:** preservar los atributos durante prepare/reprepare y probar todos los órdenes setter/prepare/execute. Upstream tiene una propuesta con regresión; revisar su estado y el cambio concreto antes de integrarla.

Relacionado: [upstream #301](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/301), [comentario con propuesta #303](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/301#issuecomment-5562178686).

### 10. P1 — La capa Unicode mezcla ABI y escribe sobre entradas

**Evidencia:** `MainUnicode.cpp:88,129,138,166-209` usa `sizeof(wchar_t)` y conversiones de `wchar_t*` sobre buffers de `SQLWCHAR`. Con unixODBC habitual ambos tipos tienen distinto ancho. Además, con longitud explícita lee `wcString[length]` y modifica temporalmente ese elemento; la entrada no tiene por qué incluir un terminador adicional ni ser escribible. Un error `size_t(-1)` de conversión tampoco se maneja antes de usar la longitud.

**Impacto:** corrupción, lecturas fuera de entrada y conversión incorrecta. No es exclusivamente un problema de Linux: modificar la entrada con longitud explícita también es incorrecto en Windows.

**Corrección:** convertir sobre los tipos y longitudes de ODBC sin modificar el origen, controlar errores y verificar terminadores y unidades de bytes/caracteres. Probar Unicode no ASCII y buffers de tamaño exacto en Windows y Linux.

Relacionado: [fork #7](https://github.com/jabrugger/firebird-odbc-driver/issues/7). El issue [upstream #320](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/320) reporta un fallo Unicode de la versión 2.0.5; no se afirma que tenga idéntica causa en este checkout.

### 11. P1 — Handles nulos e índices negativos alcanzan desreferencias

**Evidencia:** `Main.cpp:157-162` usa el handle sin validarlo; `SQLCancel` hace lo mismo (`:210-214`). Las macros `GUARD_*` (`Main.h:42-61`) implementan bloqueo, no validación. `OdbcDesc::sqlGetDescField` sólo verifica el límite superior (`OdbcDesc.cpp:341-358`), y `getDescRecord` indexa `records[number]` sin rechazar valores negativos (`OdbcDesc.h:142-161`).

**Impacto:** caídas y accesos fuera de memoria. El Driver Manager puede filtrar algunas entradas, pero los exports del driver siguen siendo inseguros.

**Corrección:** validar handle y tipo antes de bloquear o convertir; distinguir índices de encabezado, bookmark y registros según la función, y devolver el resultado/SQLSTATE correspondiente. Probar directamente exports y también a través del Driver Manager.

Relacionado: [fork #6](https://github.com/jabrugger/firebird-odbc-driver/issues/6), [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9).

### 12. P1 — ABI y metadatos de descriptores incorrectos en 64 bits

**Evidencia:** `OdbcDesc.cpp:535-540,600-603,639-642` escribe DISPLAY_SIZE, LENGTH y OCTET_LENGTH mediante tipos de 32 bits, aunque los campos requieren SQLLEN/SQLULEN. `Main.cpp:1011-1018` limita la firma `SQLLEN*` de SQLColAttribute a `_WIN64`, dejando `SQLPOINTER` en Linux. Esto no coincide con la declaración de unixODBC y puede generar una sobrecarga C++ en lugar del símbolo C; upstream reporta el símbolo mangled, pendiente de verificación local en Linux.

El IRD se dimensiona en `OdbcDesc.cpp:96-98`, pero los getters leen registros sin completar primero sus metadatos. La API puede devolver los valores iniciales de `DescRecord` tras prepare.

**Corrección:** usar tipos ODBC exactos por campo y firmas correctas por plataforma, verificar exports ELF y completar los registros desde metadatos antes de leerlos. Usar sentinelas en la mitad superior de los valores de 64 bits.

Relacionado: [upstream #316](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/316), [fork #38](https://github.com/jabrugger/firebird-odbc-driver/issues/38). Referencia: [ODBC de 64 bits](https://learn.microsoft.com/en-us/sql/odbc/reference/odbc-64-bit-information).

### 13. P1 — Lifetime manual y bloqueo condicionado al estado mutable

**Evidencia:** `CServiceManager::release` lee `useCount` después de `delete this` (`IscDbc/ServiceManager.cpp:868-873`). `SafeConnectThread` adquiere el lock cuando está conectado, pero su destructor sólo lo libera si sigue conectado (`OdbcConnection.h:170-183`). `sqlDisconnect` cambia `connected` a false dentro de esa operación (`OdbcConnection.cpp:1142-1145`).

**Impacto:** uso de memoria liberada y pérdida del balance lock/unlock en la ruta normal de disconnect, incluso sin necesitar una carrera entre dos threads.

**Corrección:** devolver cero inmediatamente después de liberar y auditar referencias; registrar en el guard si adquirió el mutex y liberarlo incondicionalmente conforme a ese registro. Asegurar además la vida útil del objeto que contiene el lock.

Relacionado: [fork #47](https://github.com/jabrugger/firebird-odbc-driver/issues/47), [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34).

### 14. P1 — Credenciales en logs de depuración

**Evidencia:** `Main.cpp:244-256` registra `authentication`; `:499-509` registra cadenas de conexión completas. `CMakeLists.txt` habilita DEBUG/LOGGING para Debug en Unix sin sanitizadores.

**Impacto:** exposición de contraseña a quienes accedan a logs. El riesgo depende de compilar/activar esas rutas; no se afirma que todas las builds Release registren secretos.

**Corrección:** eliminar contraseñas de logs y redactar atributos sensibles. Respetar longitudes explícitas al registrar cualquier cadena ODBC. Auditar también wrappers W.

Relacionado: [fork #21](https://github.com/jabrugger/firebird-odbc-driver/issues/21). No considero que devolver atributos en la cadena de salida sea automáticamente un defecto: requiere evaluar su contrato y política de exposición separadamente.

### 15. P2 — Longitudes de salida incumplen el contrato ODBC

**Evidencia:** `returnStringInfo` desreferencia siempre `returnLength` y reemplaza la longitud completa por la truncada (`OdbcObject.cpp:59-100`). `SQLGetConnectAttr` reemplaza el puntero del caller por la dirección de una variable local (`OdbcConnection.cpp:2175-2184`); el caller no recibe la longitud.

**Impacto:** fallos con punteros opcionales y aplicaciones que no pueden dimensionar o reintentar correctamente sus buffers.

**Corrección:** preservar la longitud total sin terminador, validar punteros según cada API y aplicar semántica correcta de consulta de longitud. Revisar los callers del helper, no sólo una función.

Relacionado: [fork #11](https://github.com/jabrugger/firebird-odbc-driver/issues/11), [#36](https://github.com/jabrugger/firebird-odbc-driver/issues/36), [upstream #188](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/188). Referencias: [SQLGetInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetinfo-function), [SQLGetConnectAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetconnectattr-function).

### 16. P2 — Versionado y capacidades incoherentes

**Evidencia:** `SQLSetEnvAttr` acepta cualquier valor para ODBC_VERSION (`OdbcEnv.cpp:225-227`), pero su getter siempre devuelve SQL_OV_ODBC3 (`:178-180`). `TypesResultSet.cpp:145` sólo reconoce igualdad con 3. `InfoItems.h:33` anuncia `SQL_AM_STATEMENT`, mientras `SQLCancel` se limita a una bandera (`OdbcStatement.cpp:2388`) y varios caminos usan el SQLSTATE antiguo S1008.

**Impacto:** una aplicación elige rutas que el driver no cumple; fijar 380 no equivale a implementar ODBC 3.8. Async, cancelación y timeouts necesitan distinguirse y probarse individualmente.

**Corrección:** validar versiones y declarar únicamente capacidades implementadas; dar resultados explícitos y coherentes para características no soportadas. Validar las capacidades mediante pruebas funcionales, no sólo getters.

Relacionado: [fork #12](https://github.com/jabrugger/firebird-odbc-driver/issues/12), [#26](https://github.com/jabrugger/firebird-odbc-driver/issues/26), [#43](https://github.com/jabrugger/firebird-odbc-driver/issues/43).

### 17. P2 — SQLGetTypeInfo modifica estado global y no ordena resultados

**Evidencia:** `IscDbc/TypesResultSet.cpp:107-130` define una tabla mutable sin ordenar por DATA_TYPE. El constructor modifica las filas de fechas globalmente según la versión de la conexión (`:145-185`), de modo que consultas de otra conexión pueden cambiar la información observada. `nextFetch` y `findType` tienen una inconsistencia adicional de índices cero/uno que requiere una regresión dedicada (`:226-245,292-298`).

**Corrección:** tabla inmutable y vista por result set, orden correcto y filtros probados para todos los códigos. No asumir que dos filas con el mismo nombre son inválidas: diferentes tipos ODBC pueden mapear a un mismo tipo SQL del servidor.

Relacionado: [fork #48](https://github.com/jabrugger/firebird-odbc-driver/issues/48). Referencia: [SQLGetTypeInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgettypeinfo-function).

### 18. P2 — Conversiones sin implementar y contadores obsoletos

**Evidencia:** `SqlTime::convert` (`IscDbc/SqlTime.cpp:31-35`) y `TimeStamp::convert` (`TimeStamp.cpp:50-55`) descartan la entrada y devuelven ceros. Existen callers en `Value.cpp:839,1038`; no se presume que todas las conversiones ODBC utilicen estas rutas. `Parameters::clear` vacía la lista sin reiniciar `count` (`Parameters.cpp:111-118`).

**Impacto:** conversiones internas incorrectas sin señalización y getters que recorren una lista vacía basándose en un conteo viejo.

**Corrección:** implementar o rechazar explícitamente las conversiones, localizar consumidores y probar la ruta completa. Reiniciar count y probar add/clear/reuse.

Relacionado: [fork #45](https://github.com/jabrugger/firebird-odbc-driver/issues/45), [#46](https://github.com/jabrugger/firebird-odbc-driver/issues/46).

## Calidad, pruebas y build

- El árbol contiene **457 declaraciones TEST/TEST_F/TEST_P** y **221 sitios GTEST_SKIP en archivos .cpp**. Los 30 archivos incluidos en el ejecutable de CMake contienen **414 declaraciones y 178 sitios GTEST_SKIP**. Son conteos estáticos: condicionales, fixtures y macros impiden interpretarlos como un porcentaje exacto de tests ejecutados u omitidos.
- `test_phase7_crusher_fixes.cpp` y `test_phase11_typeinfo_timeout_pool.cpp` están excluidos explícitamente de CMake. Sus declaraciones no acreditan cobertura ejecutable adicional. `tests/README.md` describe categorías y cifras aproximadas que no coinciden plenamente con esa selección.
- `test_null_handles.cpp` y `test_odbc38_compliance.cpp` omiten anticipadamente las comprobaciones de sus casos. Las pruebas de handles directos también dependen de Windows.
- `.github/workflows/build-and-test.yml` tiene comentada la configuración ASan por un overflow conocido. Hay un job Valgrind: no debe afirmarse que no existe ninguna comprobación de memoria.
- `tests/test_main.cpp:9-15` usa `_Exit` en Linux para evitar los destructores estáticos por una caída conocida. Esto oculta precisamente la ruta de teardown que necesita una prueba separada. La causa exacta del double free no se reprodujo en esta auditoría.
- Firebird headers y Google Test se descargan con URL por tag, sin URL_HASH (`cmake/FetchFirebirdHeaders.cmake:36-46`, `tests/CMakeLists.txt:30-34`). Agregar hashes para verificar contenido y reproducibilidad; las descargas usan HTTPS, por lo que la falta de hash no demuestra por sí sola compromiso.
- CMake suprime advertencias relevantes de CRT. Recuperarlas progresivamente y concentrar wrappers, validación y copias en helpers comunes reduciría errores repetidos. La compilación local sí emitió siete advertencias C4312 en `OdbcJdbcSetup/Setup.cpp:590,665,669,676,683,697,698`: conversiones de HFILE a HANDLE de mayor ancho. Conviene migrar esas operaciones de archivo a una API consistente y verificar cierre y manejo de errores; no basta con silenciar los casts.

Issues relacionados: [fork #32](https://github.com/jabrugger/firebird-odbc-driver/issues/32), [#33](https://github.com/jabrugger/firebird-odbc-driver/issues/33), [#30](https://github.com/jabrugger/firebird-odbc-driver/issues/30), [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31).

## Correcciones al informe previo y al backlog

1. **No cambiar SQL_NO_DATA a SQL_SUCCESS de manera general.** Para un driver ODBC 3.x, un searched UPDATE/DELETE sin filas puede devolver SQL_NO_DATA. La afirmación A-8 del informe previo es incorrecta. Sí conviene revisar la igualdad estricta con SQL_OV_ODBC3 para la variante 3.8. Referencia: [SQLExecute](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlexecute-function).
2. **SQLGetStmtAttr no requiere siempre escribir 4 bytes.** La documentación prescribe buffers SQLULEN para valores numéricos ordinarios. La escritura mediante intptr_t no demuestra por sí sola el overflow que afirma A-1. Evaluar cada atributo y su tipo. Referencia: [SQLGetStmtAttr](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetstmtattr-function).
3. **El filtro de SQLGetTypeInfo no limita SQL_ALL_TYPES a una fila.** La rama restrictiva se ejecuta cuando dataTypes != 0; SQL_ALL_TYPES vale cero. Permanecen los problemas de orden, estado global e índices. Dos nombres SMALLINT tampoco demuestran duplicación indebida si representan tipos ODBC distintos.
4. **Parameters::clear sí deja parameters nulo.** El bucle avanza el miembro hasta NULL; lo que no reinicia es count. No describir ambos campos como colgantes.
5. **No equiparar número de sitios skip con porcentaje ejecutado.** Los archivos excluidos y las macros hacen incorrecto inferir cobertura real a partir del conteo global.
6. Los issues agrupan causas compartidas. #2, #36 y #4 deben coordinarse como trabajo de parser/copias/builders; #9/#12/#38 y upstream #316 comparten trabajo de ABI/descriptores; #24/#40 y upstream #299/#301/#306/#307/#309 comparten binding y ciclo de vida. Mantener pruebas diferenciadas aun cuando el arreglo comparta helpers.

No se recomienda cerrar automáticamente ninguno de los restantes issues basándose en esta revisión. Los problemas de arrays, blobs, carga de bibliotecas, setup, DTC y parsers de respuestas requieren ampliar las reproducciones y el análisis de vida útil en sus plataformas.

## Secuencia propuesta de remediación

1. Corregir formato de errores y primitivas de memoria; incorporar regresiones de longitudes y entradas exactas. Validar bajo sanitizadores antes de seguir.
2. Resolver KEYSET_SIZE, offsets/strides y restauración tras excepciones. Verificar datos almacenados y filas devueltas, además del código de retorno.
3. Completar handles, descriptores y firmas ABI. Probar Windows x64/x86 y Linux con verificación de símbolos y sentinelas de 64 bits.
4. Reescribir conversión W y reactivar ASan; agregar prueba de salida normal en Linux sin `_Exit`.
5. Alinear diagnósticos, versiones y capacidades; habilitar las regresiones pertinentes en el mismo cambio que las corrige. Exigir que nuevos skips se revisen explícitamente.

## Verificación local

Se verificó la existencia de Visual Studio Community 2026 mediante vswhere. CMake está en `C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin`; MSVC está en `VC/Tools/MSVC/14.52.37025/bin/Hostx64/x64`. La comprobación inicial basada solamente en PATH fue insuficiente.

Se inició una configuración independiente en `build-audit` con generador Visual Studio 18 2026 y arquitectura x64. Detectó MSVC 19.52 y Windows SDK 10.0.26100. CMake advierte que `x64` no coincide con las variantes AMD64/x86_64 que reconoce su detección y define arquitectura genérica: falta contemplar el nombre que produce el generador. El versionado también encontró la restricción local de ownership de Git; eso corresponde al entorno, no demuestra un defecto de seguridad del driver.

La primera configuración falló al resolver github.com dentro del entorno restringido. Al reintentar con acceso de red pudo descargar las dependencias y terminó correctamente. El bloqueo de ownership de Git se resolvió para el proceso mediante GIT_CONFIG_COUNT, sin cambiar la configuración global. Este clon no tiene tags y el versionado usó el fallback 0.0.0.0.

**Build:** `cmake --build build-audit --config Release --parallel 4` terminó con código 0. Se generaron `build-audit/Release/FirebirdODBC.dll` y `build-audit/tests/Release/firebird_odbc_tests.exe`. El registro está en [build-audit/build.log](../../evidence/2026-12-20/logs/build.log). No se cambió código para conseguir la compilación.

**Suite existente:** el ejecutable encontró 388 casos, cero fallos y **388 omitidos**. No estaba definida FIREBIRD_ODBC_CONNECTION; este resultado no demuestra conformidad ni funcionamiento contra Firebird. La diferencia con las 414 declaraciones estáticas corresponde a 26 casos de OdbcString excluidos por el preprocesador. Registros: [tests.log](../../evidence/2026-12-20/logs/initial-no-connection-tests.log) y [gtest-results.json](../../evidence/2026-12-20/data/initial-no-connection-gtest-results.json).

**Comprobación directa de la DLL recién compilada:** se ejecutó [audit_smoke.py](../../evidence/2026-12-20/scripts/audit_smoke.py) con ctypes, sin Driver Manager ni conexión externa. Resultado en [smoke-results.json](../../evidence/2026-12-20/data/smoke-results.json):

| Comprobación | Resultado observado |
|---|---|
| Set ODBC_VERSION=3 y lectura | SQL_SUCCESS; devuelve 3 |
| Set ODBC_VERSION=380 y lectura | SQL_SUCCESS; devuelve 3, no 380 |
| Set ODBC_VERSION=999 y lectura | SQL_SUCCESS; acepta valor inválido y devuelve 3 |
| GetConnectAttr(CURRENT_CATALOG), buffer de 32 bytes, longitud inicial 777 | SQL_SUCCESS; devuelve cadena vacía pero deja la longitud en 777 |

Esto reproduce localmente los hallazgos 15 y 16. Los demás hallazgos siguen siendo conclusiones de revisión estática con las referencias externas indicadas. No se ejecutaron las rutas de corrupción de memoria deliberadamente ni se verificó el comportamiento de Linux. Los artefactos `build-audit` quedan en un directorio ignorado por Git; el informe y la captura de issues son archivos nuevos, sin commit.

## Ejecución de integración con Firebird instalado

Se creó una base nueva y exclusiva en `C:/Proyectos/firebird-odbc-driver/build-audit/integration/audit-utf8.fdb`, con charset UTF8 y páginas de 8192 bytes. Se usó el motor embebido y el cliente de **Firebird 3.0.10.33601 x64** instalado en `C:/Program Files/Firebird/Firebird_3_0`. No se modificaron bases existentes ni se detuvieron servicios. La conexión embebida evita depender de credenciales o configuración de un servidor existente.

Se configuró únicamente el DSN de usuario **Firebird ODBC Audit 35fae3e**, en `HKCU/Software/ODBC/ODBC.INI`, con Driver apuntando a `build-audit/Release/FirebirdODBC.dll`. No se reemplazó el registro de un driver instalado ni se creó un DSN de sistema. La contraseña de ensayo no se guarda en el DSN. El DSN y la base se conservan para repetir las pruebas.

La conexión de verificación por el administrador ODBC devolvió SQL_SUCCESS, SQL_DRIVER_NAME=FirebirdODBC y SQL_DBMS_VER=`03.00.33601 WI-V Firebird 3.0`. SQL_DRIVER_VER devolvió `00.00.000`, consistente con el fallback de versión de este clon sin tags. SHA256 de la DLL probada: `70F709CE605610A64DF582192682043C6D3D6A12115983A30995D223C1181DB3`.

| Ejecución | Descubiertos | Aprobados | Omitidos | Fallos | Duración |
|---|---:|---:|---:|---:|---:|
| CTest, un proceso por caso, timeout de 30 s | 388 | 222 | 166 | 0 | 32,74 s |
| Google Test, suite completa en un proceso | 388 | 222 | 166 | 0 | 10,937 s |

Ambas ejecuciones terminaron con código 0. No hubo timeouts ni caídas. La segunda comprueba además la convivencia de los tests en un proceso; no sustituye un ensayo de concurrencia o de larga duración. Se ejecutó el driver Release recién compilado, sin cambios en el código ni eliminación de skips.

Los **166 omitidos (42,8%)** incluyen validación de handles nulos (65), ODBC 3.8 (12), GUID/tipos FB4+ (14), arrays, descriptores, timeouts, pooling y savepoints. El caso de contraseña inválida se omite porque el modo embebido no verifica esa contraseña. Por tanto, cero fallos no acredita seguridad, compatibilidad completa ni autenticación remota; tampoco valida Firebird 4/5 o Linux.

Desglose de las omisiones observadas, agrupado por las suites y mensajes de esta ejecución:

| Motivo/área | Omitidos |
|---|---:|
| Handles nulos: correcciones de prevención de crashes aún no integradas | 65 |
| GUID y tipos FB4+ | 14 |
| ODBC 3.8 | 12 |
| Arrays de parámetros: 11 por crash conocido, 1 por operation pointer | 12 |
| Descriptores: copia/asignación de registros y un skip de deadlock | 8 |
| Timeouts, async, cancelación y reset de conexiones | 23 |
| Diagnósticos y longitudes de truncamiento/nombre de cursor | 8 |
| TypeInfo y detección de versión del servidor | 5 |
| Cursores scrollables | 4 |
| Savepoints | 4 |
| ConnSettings | 3 |
| Conversión wide | 1 |
| Expectativas divergentes sobre escapes/capacidades | 6 |
| Contraseña inválida no comprobable en modo embebido | 1 |
| **Total** | **166** |

La conexión a la base está funcionando: ninguna omisión de esta ejecución indica FIREBIRD_ODBC_CONNECTION ausente. Los mensajes exactos por caso están en [skip-reasons.json](../../evidence/2026-12-20/data/skip-reasons.json). **No corresponde interpretar todos como funcionalidades sin implementar:** seis casos de escapes están omitidos porque esperan ausencia de funciones o passthrough, mientras el driver anuncia/procesa escapes. Es necesario revisar sus expectativas contra ODBC antes de habilitarlos o usarlos como requisito de un arreglo. Además, un skip de wide y uno de descriptores mencionan fallos de Linux pese a haberse omitido también en Windows; las condiciones de plataforma necesitan revisión. El texto del skip de wide invierte el ancho habitual de SQLWCHAR/wchar_t en unixODBC y no es una descripción técnica fiable.

Evidencia: [resumen conservado fuera del build](../../evidence/2026-12-20/data/test_results.json), [CTest JUnit](../../evidence/2026-12-20/logs/ctest-utf8.xml), [log CTest](../../evidence/2026-12-20/logs/ctest-utf8.log), [resultado Google Test](../../evidence/2026-12-20/data/gtest-utf8.json), [log Google Test](../../evidence/2026-12-20/logs/gtest-utf8.log), [verificación de conexión](../../evidence/2026-12-20/data/probe-results.json) y [propiedades verificadas con isql](../../evidence/2026-12-20/logs/database-properties.log).

Para repetir CTest desde la raíz, ejecutar `./build-audit/integration/run-suite.ps1` en una sesión que pueda acceder al motor instalado y al DSN del usuario. La variable FIREBIRD_ODBC_CONNECTION se establece sólo para esa ejecución y se restaura después. La configuración y las herramientas auxiliares están en `build-audit/integration`; no se incluyeron bases ni binarios en Git.

## Tracker y propuestas de la comunidad

El contraste de reportes históricos, issues del fork y los 16 PRs abiertos está en [community.es.md](community.es.md). La captura de revisiones exactas y estado de CI se conserva en [community.json](../../evidence/2026-12-20/data/community.json). No se integró ningún PR durante esta auditoría.

## Corrección y ampliación de los tests ODBC

Siguiendo el criterio acordado, la documentación ODBC es la referencia primaria; el driver ODBC de SQL Server queda como referencia secundaria de interoperabilidad si una ambigüedad no se resuelve en el contrato. No se ejecutó SQL Server ni se copiaron extensiones específicas de ese motor como requisitos de Firebird.

Se modificaron `tests/test_escape_sequences.cpp`, `tests/test_descriptor.cpp`, `tests/test_wchar.cpp` y la documentación de tests. **La DLL conserva exactamente el SHA256 anterior.** Las seis omisiones con expectativas de passthrough/capacidades cero fueron reemplazadas por pruebas del contrato; los dos skips de plataforma ahora se limitan a no-Windows. Los demás 158 skips permanecen como límites explícitos de cobertura.

Los tests de escapes incluyen:

- SQLNativeSql/SQLNativeSqlW con SQL_NTS y longitud explícita sin terminador, preservación de entrada, paridad de longitud y conteo correcto de caracteres. Se ejecuta el resultado con NOSCAN_ON, de modo que una segunda traducción no encubra una salida sin traducir.
- 53 muestras de funciones y casos límite, en 106 casos independientes para SQLExecDirect y SQLPrepare/SQLExecute. Cubren cada bit de función escalar actualmente anunciado, más NULL/vacío, espacios finales, anidamiento y límites de año bisiesto. Se consultan las capacidades: una función opcional no anunciada puede omitirse, una anunciada que falla debe fallar el test.
- Comprobación de valores, indicadores de longitud/no-NULL y fin del result set. La cobertura es por muestras y casos límite; no es una prueba exhaustiva de todos los argumentos posibles.
- Copia de ARD: tipos, punteros de datos/indicadores, longitudes de ancho completo y ausencia de cambios en la copia tras rebind del origen. El test anterior sólo comprobaba el contador y por eso pasaba sin detectar el problema de longitudes.

La compilación del ejecutable corregido terminó correctamente. **CTest final: 490 descubiertos, 309 aprobados, 158 omitidos, 23 fallos; 46,22 segundos.** No hubo timeouts ni crashes. Es un resultado de suite fallida por aserciones activas, no una ejecución verde. El resumen persistente está en [2026-12-20_corrected_test_results.json](../../evidence/2026-12-20/data/corrected_test_results.json); logs y JUnit en [ctest-corrected-final.log](../../evidence/2026-12-20/logs/ctest-corrected-final.log) y [ctest-corrected-final.xml](../../evidence/2026-12-20/logs/ctest-corrected-final.xml).

Los 23 casos fallidos corresponden a seis problemas, no a 23 defectos independientes:

| Problema reproducido | Casos fallidos | Observación y contrato |
|---|---:|---|
| Longitud de SQLNativeSql/W | 2 | Para una salida de 39 caracteres, la ruta W informa 78 cuando la entrada tiene longitud par. Se reproduce llamando directamente SQLNativeSqlW de la DLL; el export ANSI directo informa 39 correctamente. El wrapper decide unidades por paridad (`MainUnicode.cpp:754-760`) y el Driver Manager expone el problema también a la llamada ANSI de integración. No atribuir el fallo al export ANSI directo. |
| SQL_DESC_OCTET_LENGTH | 1 | Con SQLLEN inicializado en -1, el getter devuelve -4294967296 en vez de 4/50 tras bind/copy. Sigue escribiendo sólo 32 bits y las longitudes inferiores tampoco corresponden a los buffers. Confirma parte del hallazgo 12; no prueba por sí solo que la causa esté exclusivamente en la copia. |
| Función escalar LOG | 2 | La capacidad está anunciada, pero `{fn LOG(2)}` produce error de función. El contrato exige logaritmo natural; la referencia nativa LN(2) funciona. |
| Función escalar LENGTH | 8 | Está anunciada, pero falla por sintaxis para texto normal, espacios finales, vacío y NULL, en ambas rutas de ejecución. La referencia ODBC cuenta caracteres excluyendo espacios finales. |
| Función escalar DAYOFYEAR | 8 | Devuelve un valor menor en uno: para 29/02/2024 devuelve 59 en vez de 60; también falla primer día y último día de años comunes/bisiestos. El rango ODBC empieza en 1, no en 0. |
| Función escalar DATABASE | 2 | SQL_FN_SYS_DBNAME está anunciado, pero la sintaxis ODBC `{fn DATABASE()}` da error. El traductor local registra DBNAME en vez del nombre ODBC DATABASE. |

La atribución de la longitud se verificó con un proceso de comprobación que llama a ambos exports directamente, evitando el Driver Manager: [probe-direct-results.json](../../evidence/2026-12-20/data/probe-direct-results.json). No se usó la paridad de entrada para ajustar las expectativas: se exige la misma unidad correcta en ambos casos.

Referencias de contrato: [SQLNativeSql y sus unidades](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlnativesql-function), [funciones numéricas](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/numeric-functions), [funciones de cadenas](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/string-functions), [funciones fecha/hora](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/time-date-and-interval-functions) y [funciones de sistema](https://learn.microsoft.com/en-us/sql/odbc/reference/appendixes/system-functions).

Estos resultados reemplazan la impresión de conformidad que podía dar el cero fallos de la suite original. Los nuevos casos no fueron desactivados ni se relajaron sus expectativas para adaptarlos al driver. La corrección del código del driver queda identificada por estas regresiones reproducibles y no se mezcló con el cambio de tests.

## Evidencia preparada para publicación

Los enlaces de resultados apuntan a copias textuales conservadas en [audit/2026-12-20](evidence-index.md), para que puedan revisarse desde GitHub. Las bases y los binarios permanecen locales. El runner publicable [tests/run_isolated_audit.py](../../../../tests/run_isolated_audit.py) crea otra base y un DSN temporal con nombre válido, y limpia sólo ese DSN. Se validó desde cero en una segunda base: 490 casos, 309 aprobados, 158 omitidos y 23 fallos, código CTest 8. La ejecución coincide con los resultados anteriores.

Las expresiones anteriores sobre ausencia de publicaciones describen la fase de análisis. El [registro de publicación](github.es.md) mantiene los enlaces a issues/PR posteriores.
