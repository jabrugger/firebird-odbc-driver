[English](firebird-matrix.md) | **Español**

# Matriz de compatibilidad del driver ODBC de Firebird

Estos resultados de Windows x64 corresponden al [commit ff626c1](https://github.com/jabrugger/firebird-odbc-driver/commit/ff626c1b20773b98974c1884f4efabb6e6e6c50b) del fork. La misma DLL Release se ejecutó contra bases UTF8 aisladas en las tres versiones mayores de Firebird de la matriz. Registran un build desde el código fuente, no un release.

| Motor | Build Windows x64 | Descubiertos | Aprobados | Omitidos | Fallidos |
| --- | --- | ---: | ---: | ---: | ---: |
| [3.0.14](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.14) | 33856 | 550 | 543 | 7 | 0 |
| [4.0.7](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.7) | 3271 | 550 | 550 | 0 | 0 |
| [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 1812 | 550 | 550 | 0 | 0 |

## Listas de binding y SQLGetTypeInfo

Los [resultados de 550 casos](audit/evidence/2026-12-20/data/firebird-matrix-typeinfo-lists.json) conservan todos los aprobados anteriores. Tres pruebas nuevas cubren el crecimiento ordenado, la propiedad de los buffers de transacciones, el acceso disperso y el binding inverso de 105 columnas. Dos comparan SQL_ALL_TYPES con las filas filtradas e intercalan result sets de ODBC 2, 3 y 3.8. La ejecución final incluye la limpieza de identificadores de esquema y la eliminación del código desactivado de reset de statements.

Dos builds independientes de Windows x64 basados en upstream 35fae3e usaron pruebas dirigidas en cada motor. En el [PR #323](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/323), el orden fallaba antes del cambio y las dos pruebas de metadatos pasaron después. Las tres pruebas de listas pasaron para el [PR #324](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/324). Linux, los sanitizadores y la inyección de fallos de memoria siguen sin verificar.

## Integración del fork

Los [resultados de 545 casos](audit/evidence/2026-12-20/data/firebird-matrix-integration.json) combinan los cambios hasta #70 con el master del fork en ada6f81. Se conservaron todos los aprobados anteriores. Los 18 casos adicionales incluyen reinicio de conexión, anchos de descriptores, validación de buffers numéricos, escapes escalares, manejo de memoria y rollback repetido a savepoint. La verificación de compatibilidad de ConnSettings vacío vuelve a estar activa. Ejecutar SQL al iniciar sesión sigue sin soportarse.

El [PR upstream de savepoints](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/322) tiene validación propia. Al aplicar las tres pruebas nuevas sobre upstream 35fae3e, ambos casos de savepoint fallaron y el control de rollback completo pasó en cada motor. Las tres pasaron en cada motor con el parche aislado. Esto es independiente de la suite del fork.

**Alcance.** Se siguen los issues que aplican al driver actual para Firebird 3 y posteriores. Se excluyen los reportes limitados al driver legacy 2.x. Los reportes viejos se reproducen con el código actual antes de proponer un parche. Linux y los sanitizadores siguen sin verificar.

## Sentencias Unicode y datos CHAR fijos

El [PR borrador #70](https://github.com/jabrugger/firebird-odbc-driver/pull/70) agrega [ocho casos aprobados](audit/evidence/2026-12-20/data/firebird-matrix-statement-text.json), entre ellos seis pruebas directas de la DLL y dos del codificador. Se conservaron todos los aprobados anteriores.

- [SQLPrepareW](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlprepare-function?view=sql-server-ver17) y [SQLExecDirectW](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlexecdirect-function?view=sql-server-ver17) aceptan prefijos de solo lectura medidos en unidades SQLWCHAR. Una consulta larga supera las 32.767 unidades. Los punteros y longitudes inválidos informan HY009 y HY090. Una conexión UTF8 rechaza un par sustituto incompleto con 22018.
- Los codificadores UTF8 y UNICODE_FSS respetan capacidades de salida cero, exactas y cortas. La prueba FSS cubre solo el codificador; las bases usaron UTF8.
- Antes de la corrección de CHAR fijo, los tres motores devolvían seis bytes en lugar de diez por SQL_C_CHAR para un literal de seis caracteres con un acento y un carácter suplementario. [SQLGetData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdata-function?view=sql-server-ver17) ahora informa los bytes restantes y conserva los espacios lógicos. La prueba por fragmentos verifica 01004, el fragmento siguiente y SQL_NO_DATA.

Cuatro pruebas de sentencias anchas están habilitadas en Linux. No se ejecutaron Linux ni los sanitizadores. La salida ancha, otros tipos de destino y la decodificación multibyte requieren validación aparte.

## Registros de diagnóstico

El [PR borrador #69](https://github.com/jabrugger/firebird-odbc-driver/pull/69) agrega [seis pruebas directas de la DLL](audit/evidence/2026-12-20/data/firebird-matrix-diagnostics.json). Las seis y todos los aprobados anteriores pasaron en cada motor aplicable. Un identificador UTF8 entre comillas en un error real de Firebird verifica la conversión del mensaje y el campo de fila SQLLEN.

[SQLGetDiagRec](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdiagrec-function?view=sql-server-ver17) conserva el registro original ante truncamientos y lecturas repetidas. SQLGetDiagRecW cuenta unidades SQLWCHAR, mientras que [SQLGetDiagField](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdiagfield-function?view=sql-server-ver17) usa bytes para los campos de texto ancho. Las pruebas cubren salidas opcionales, pedidos inválidos, límites exactos, consultas de longitud y el consumo legacy de SQLErrorW.

Cuatro pruebas de diagnóstico de test_wide_errors.cpp vuelven a estar habilitadas en Linux. No se ejecutaron Linux ni los sanitizadores. Quedan fuera de esta validación otras APIs Unicode, handles obsoletos inválidos, el seguimiento completo de códigos de retorno y los campos de función dinámica.

## Catálogos, creación de bases y parámetros por partes

El [PR borrador #68](https://github.com/jabrugger/firebird-odbc-driver/pull/68) agrega **13 regresiones**. Todas pasaron en cada motor y se conservaron los aprobados anteriores. Los [resultados de 513 casos](audit/evidence/2026-12-20/data/firebird-matrix-catalog-putdata.json) incluyen los nombres nuevos, las omisiones, las versiones de cada motor y los hashes de paquetes, ejecutable, DLL e informes XML.

| Área | Comportamiento verificado |
| --- | --- |
| Filtros de catálogo (#2, #4, #7, #36) | SQLTables, SQLColumns y SQLPrimaryKeys manejan apóstrofes. Los patrones de búsqueda distinguen el comodín de un carácter del guion bajo escapado. Los nombres de clave primaria se comparan literalmente. Se prueban longitudes explícitas, entradas de 1.400 bytes, una lista larga de tipos de tabla y entrada ancha sin terminador final. |
| Creación de bases (#4) | Firebird recibe la ruta y parámetros tipados mediante [IProvider::createDatabase](https://github.com/FirebirdSQL/firebird/blob/master/examples/interfaces/01.create.cpp). Ninguna sentencia SQL incluye la contraseña. Cada ejecución rechazó un tamaño de página mal formado y luego creó una segunda base en una ruta con apóstrofe. SQL confirmó UTF8, páginas de 8192 bytes y dialecto 3. |
| Datos en ejecución (#15, #19, #24, #27, #41) | La ejecución repetida conserva el token y el marcador de longitud de la aplicación. Se prueban fragmentos anchos explícitos y terminados, cero embebido en un BLOB de texto, texto vacío frente a NULL SQL, cancelación y reutilización, y diagnósticos directos del driver para longitudes inválidas, punteros nulos y secuencia de llamadas. |
| Arrays de parámetros | Los arrays comunes siguen cubiertos. No se soporta enviar un array de parámetros por partes: el driver devuelve HYC00 antes de escribir la primera fila, incluso si el parámetro diferido aparece más adelante en el lote. |

Para [SQLPutData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlputdata-function) y [SQLParamData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlparamdata-function), la suite verifica HY009 para un puntero inválido, HY010 para un error de secuencia, HY019 para valores fijos repetidos, HY020 para concatenación con NULL y HY090 para una longitud de fragmento inválida.

**Límites.** El SQL de catálogo usa literales Firebird escapados y consultas de tamaño dinámico. Los filtros de privilegios para no administradores se revisaron en el código, pero la cuenta de prueba fue SYSDBA. La suite no demuestra el comportamiento completo de SQL_ATTR_METADATA_ID, la creación remota de bases, el manejo de un par sustituto partido entre llamadas, la portabilidad a Linux ni la cobertura con sanitizadores. El runner aislado aporta la ruta de creación; una ejecución manual en Windows sin él omite ese caso.

## Seguridad de conexión y conversiones numéricas (anterior)

El [PR borrador #67](https://github.com/jabrugger/firebird-odbc-driver/pull/67) agrega **13 regresiones**. Los 480 aprobados comunes anteriores siguen en verde y las siete pruebas específicas de versión también pasan en 4 y 5. El [informe de 500 casos](audit/evidence/2026-12-20/data/firebird-matrix-connection-safety.json) registra cada nombre de prueba, las exclusiones por versión y los hashes de paquete, DLL, ejecutable y XML.

**Compatibilidad de aplicaciones.** Las contraseñas literales se aportan en PWD o Password, incluso las de más de 40 caracteres. Una cadena de conexión completada o un file DSN guardado ya no aportan credenciales para reconectar: la aplicación debe entregarlas por separado. El driver sigue leyendo la configuración de DSN existente. Este cambio no migra credenciales guardadas antes.

- **#2, #7, #21, #36.** Siete pruebas de exports directos cubren longitudes explícitas sin NUL final, entrada de browse mal formada, un atributo entre llaves de más de 1 KiB, conteo de caracteres, truncamiento, omisión de contraseñas y reutilización de file DSN. Un archivo temporal de Windows comenzó con dos campos de contraseña ficticios; al guardar se quitaron y una conexión posterior no modificó el archivo. Cada motor aceptó una contraseña aleatoria de 48 caracteres en loopback y rechazó la modificada con 28000. El registro en log de argumentos de conexión se eliminó según inspección del código; no se ejecutaron builds Debug. Ver [SQLDriverConnect](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqldriverconnect-function) y [SQLBrowseConnect](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlbrowseconnect-function).
- **#5, #39.** La salida de enteros exactos y escalados usa la capacidad en bytes tanto para SQL_C_CHAR como para SQL_C_WCHAR. Se prueban cero, el mínimo BIGINT con signo, magnitud de numeric empaquetado, terminadores y canarios. Perder dígitos enteros da SQL_ERROR / 22003. Truncar solo decimales en texto da SQL_SUCCESS_WITH_INFO / 01004 con la longitud completa en bytes. Ver [SQLGetData](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgetdata-function).
- **#24, #40.** Dos casos nuevos de fetch fallaban porque al preparar un resultado se descartaban los punteros de estado y cantidad de filas de la aplicación. Un lote mixto informa ahora SQL_ROW_SUCCESS y SQL_ROW_ERROR por separado con SQL_SUCCESS_WITH_INFO. Una única fila estática fallida devuelve SQL_ERROR.
- **Alcance pendiente.** Otros helpers de cadenas compartidos, el manejo de DSN legacy, la portabilidad de Unicode fuera del BMP, conversiones GUID, SQLSetPos, Linux y sanitizadores requieren trabajo aparte. La matriz de Windows no certifica esos caminos.

## Revisión de las 143 omisiones comunes (anterior)

El [PR borrador #66](https://github.com/jabrugger/firebird-odbc-driver/pull/66) continúa el [PR #65](https://github.com/jabrugger/firebird-odbc-driver/pull/65). Comparar el [punto de control de 497 casos](audit/evidence/2026-12-20/data/firebird-matrix-expanded.json) con los [resultados de 487 casos y el destino de cada omisión previa](audit/evidence/2026-12-20/data/firebird-matrix-restored.json).

- **118** pasaron con el mismo nombre, incluido un fallo de login real tras un login de control exitoso. Cambiaron varias aserciones y fixtures.
- **22** se reemplazaron o consolidaron. Por ejemplo, dos llamadas a descriptores que usaban dos handles nulos, ocho escenarios inválidos de reset de aplicación y supuestos sobre metadatos opcionales y temporizadores. Los reemplazos prueban el contrato real de la API; no demuestran soporte para las funciones que se suponían.
- **3** dependían de una extensión ConnSettings no documentada para ejecutar SQL durante el login, que el driver no tiene. También se borraron dos archivos fuente duplicados que nunca estuvieron en el build y no afectan los conteos.
- El PR #66 conservó **347** aprobados comunes anteriores y las **23** regresiones originales, y agregó 15 nombres de prueba. En 3.0.14 solo se omiten siete casos de Firebird 4+. No quedan omisiones comunes.

## Defectos y límites

| Área | Observado y verificado en este build |
| --- | --- |
| Handles y descriptores (#6, #9, #12) | Los exports directos rechazan handles nulos antes de bloquear. Las pruebas de descriptores cubren cambios de cantidad, copias independientes y un par válido cuando alguno de los handles de copia es nulo. Los punteros inválidos arbitrarios quedan fuera de alcance. |
| Arrays y transacciones (#24, #61) | Se ejercitan stride de ancho fijo, offset en bytes, cambios de tamaño de lote, filas ignoradas, fallo intermedio y reutilización. ROLLBACK TO conserva el trabajo previo de la transacción. |
| Cancelación (#43) | Un segundo hilo cancela un bloque en ejecución acotado. El statement devuelve HY008 y se puede reutilizar. Cancelar en reposo entre fetches deja el cursor utilizable. No cubre toda la concurrencia del attachment ni las carreras de red. |
| Autenticación (#51) | El acceso embebido no verifica contraseñas, así que cada ejecución usa para este caso un servidor descartable en 127.0.0.1. Antes del arreglo, la contraseña errónea devolvía 08004 en 5.0.4. Las tres versiones informan ahora 28000 con un diagnóstico completo. |
| Capacidades (#26, #42, #48) | Versión del driver 03.51, información de tipos ordenada por resultado, modo async NONE. Los timeouts de consulta y conexión distintos de cero devuelven HYC00. El [atributo de reset pertenece al Driver Manager](https://learn.microsoft.com/en-us/sql/odbc/reference/develop-driver/upgrading-a-3-5-driver-to-a-3-8-driver). Que la aplicación sea rechazada y el estado no cambie no demuestra soporte de reset en conexiones de pool. |
| Cadenas y diagnósticos (#7, #10, #11, #36, #38) | Longitudes completas al truncar en el límite ANSI y ancho del driver, llamadas anchas a través del Driver Manager de Windows y conteos de filas SQLLEN. Durante la investigación, el manager devolvió conteos en bytes anchos en pedidos ANSI truncados de SQL_DBMS_NAME y SQL_ATTR_CURRENT_CATALOG. Ese camino traducido sigue abierto. |

## Correcciones anteriores

La [línea base de la auditoría](audit/reports/2026-12-20/audit.es.md) en Firebird 3.0.10 tenía 309 aprobados, 158 omitidos y 23 fallos con las pruebas corregidas. **Los 23 fallos nombrados se ejecutaron y pasaron en los tres motores.** Pasaron siete casos nuevos. Una prueba de handle nulo antes omitida y siete de UUID y metadatos se ejecutan en todos los motores, y otras siete en Firebird 4 y 5. La línea base no incluía Firebird 4 ni 5.

- **#1**: los diagnósticos conservan los signos de porcentaje literales. Antes, el identificador del servidor `MISSING%%TABLE` se convertía en `MISSING%TABLE`. La regresión falló con la DLL original y pasó tras el arreglo en el mismo motor 3.0.10.
- **#6 y #7**: las entradas de SQL nativo rechazan handles de conexión nulos. El camino ancho cuenta caracteres, respeta longitudes de entrada explícitas e informa longitud completa y SQLSTATE 01004 al truncar. Otras entradas de la API y el comportamiento Unicode en Unix requieren revisión.
- **#9 y #38**: los descriptores de filas de la aplicación conservan la longitud en octetos del buffer, y el getter escribe un SQLLEN completo. Siguen abiertos otros campos de descriptor y la validación de índices.
- **#54–#57**: la ejecución directa y preparada cubre LOG como logaritmo natural, LENGTH sin espacios finales, DAYOFYEAR desde uno y el escape estándar DATABASE(). Hay pruebas adicionales de llamadas anidadas y precedencia aritmética.

El criterio de aceptación es la [referencia ODBC](https://learn.microsoft.com/en-us/sql/odbc/reference/). El driver ODBC de Microsoft para SQL Server es la comparación secundaria cuando la especificación deja una elección. No se comparó con SQL Server para esta matriz.

## Reproducción y límites

La misma DLL Release x64 se compiló con MSVC 19.52 y cabeceras de Firebird 5.0.2. Cada ZIP oficial se verificó contra el digest de su release. Cada ejecución usó su isql y fbclient correspondientes, una base UTF8 nueva con páginas de 8192 bytes y un DSN de usuario temporal. La prueba consultó ENGINE_VERSION por ODBC y lo comparó con isql. El servicio 3.0.10 instalado no se tocó.

Seguir las [instrucciones del runner de Windows](../tests/README.es.md#ejecutar-las-pruebas). La tabla usa un proceso GoogleTest por motor. Usar --auth-zip con la distribución verificada correspondiente para incluir la verificación de login. El JSON incluye hashes de paquete y DLL, nombres, fallos originales y reemplazos. CTest por caso también pasó en un build anterior con 492 pruebas por motor (334 aprobadas y 158 omitidas).

## UUID y tipos nuevos de Firebird

El [primer parche](https://github.com/jabrugger/firebird-odbc-driver/pull/64) tuvo 340 aprobados y 157 omitidos por motor; sus [resultados originales](audit/evidence/2026-12-20/data/firebird-matrix.json) conservan ese punto de control. Quitar las omisiones incondicionales de la Fase 8 expuso 4 aserciones fallidas en 3 y 10 en 4 y en 5. Varias eran pedidos de funcionalidad. Un valor genérico de 16 bytes no tiene por qué ser un UUID. [SQLGetTypeInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgettypeinfo-function) permite un resultado vacío para un tipo no soportado.

- Las pruebas verifican generación de UUID, ida y vuelta como texto, lectura binaria y coincidencia entre metadatos de tipos filtrados y sin filtrar. El driver no anuncia SQL_GUID. Pedir SQL_C_GUID para la columna OCTETS probada daba SQL_SUCCESS_WITH_INFO con 07006 antes del arreglo #39; ahora devuelve SQL_ERROR con 07006. Esto verifica el reporte de errores. La conversión nativa a GUID y el problema aparte de binding de entrada (#60) siguen abiertos.
- Firebird 4 y 5 ejercitaron además INT128 más allá de BIGINT mediante un cast en el servidor, aritmética exacta DECFLOAT, lectura de DECFLOAT como double, offsets de zona horaria positivos y negativos, y BINARY(16) y VARBINARY con bytes cero. Las expresiones del servidor verifican la ejecución SQL y el transporte del resultado, no los bindings nativos de INT128 ni de tipos con zona.
- El inventario de SQLGetTypeInfo sigue sin incluir por nombre INT128, DECFLOAT, TIME WITH TIME ZONE, TIMESTAMP WITH TIME ZONE, BINARY y VARBINARY. La evidencia incluye los nombres devueltos. Esa carencia de metadatos se sigue por separado.
- Quedaron fuera de esta ejecución los hosts remotos, Linux, builds de 32 bits, sanitizadores y la comparación con SQL Server.
