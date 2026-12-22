[English](community.md) | **Español**

# Tracker ODBC y cambios propuestos por la comunidad

Publicación posterior al análisis: [PR #53](https://github.com/jabrugger/firebird-odbc-driver/pull/53), [plan de adopción #63](https://github.com/jabrugger/firebird-odbc-driver/issues/63) e [índice de issues creados/actualizados](github.es.md). Las notas de ausencia de publicaciones de este documento corresponden a la fase inicial de revisión; ningún PR comunitario fue integrado.

Revisión del 20/12/2026 sobre el checkout `35fae3e`. Complementa [la auditoría](audit.es.md). Se compararon los cuerpos de los 52 issues abiertos del fork con los 22 del proyecto oficial, y se revisaron los parches de código/pruebas de 15 PRs acotados. El PR arquitectónico #283 se evaluó por alcance, descripción y estado; no se auditó su diff completo de 604 archivos. No se aplicaron PRs ni se publicaron issues o comentarios.

## Criterio de aceptación

Primero se toma el contrato ODBC documentado: tipos exactos, anchos, longitudes, SQLSTATE, estados y capacidades. Ante una ambigüedad no resuelta, el driver ODBC de SQL Server sirve como referencia de interoperabilidad; sus extensiones y particularidades del motor no sustituyen requisitos ODBC ni se imponen a Firebird. Hay que distinguir también el comportamiento del Driver Manager del comportamiento del driver.

Los tests deben comprobar resultados y efectos observables, no solamente SQL_SUCCESS. Un cambio pequeño puede aceptarse si su regresión reproduce el defecto y cubre las salidas relevantes; si es parcial, se amplía antes de considerarlo validado. Se conserva un fallo real en la suite en lugar de cambiar la expectativa para acomodar la implementación.

## ¿Hay un tracker separado con reportes que faltan?

La [página oficial del tracker](https://www.firebirdsql.org/en/issue-tracker/) enlaza el driver ODBC a **GitHub Issues del repositorio FirebirdSQL/firebird-odbc-driver**. El tracker histórico de Jira `tracker.firebirdsql.org/browse/ODBC` no fue accesible con la herramienta web durante esta revisión; no puede asegurarse una reconciliación exhaustiva de todos sus registros.

Se comprobó la migración de muestras históricas: ODBC-183 está en [#172](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/172), ODBC-124 en [#121](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/121), ODBC-135 en [#132](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/132) y ODBC-115 en [#112](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/112). Están cerrados; no corresponde duplicarlos como nuevos defectos sin reproducir una regresión.

**Sí hay casos del tracker oficial sin un reporte específico equivalente en el fork.** Una coincidencia amplia de área no equivale a cubrir el mismo escenario. La siguiente tabla sirve para decidir qué incorporar al backlog local; no significa que sean issues nuevos para upstream.

| Reporte oficial abierto | Cobertura en el fork / acción recomendada |
|---|---|
| [#300](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/300), BIGINT queda NULL tras bind CHAR | Falta un caso específico. Prioridad alta: corrupción silenciosa; candidato para adoptar #302 con sus regresiones. |
| [#301](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/301), prepare borra punteros de rowset | Falta el escenario específico. Incorporarlo con #303. |
| [#306](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/306), offset en binding por columnas | #40 cubre otros problemas de rowsets, pero no esta causa. Incorporar regresión y #315. |
| [#307](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/307), KEYSET_SIZE altera ROW_ARRAY_SIZE | #12 menciona el getter faltante, pero no el setter que cambia la capacidad. Completar el issue o registrar el defecto específico; #314 lo aborda. |
| [#309](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/309), puntero colgante tras error en lote | #35 trata otros lifetimes. Falta este camino concreto de excepción; incorporar #313 y dependencias. |
| [#295](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/295), GUID enviado como bytes/texto incorrectos | #39 sólo menciona truncamiento de GUID en salida; no cubre este binding de entrada. Incorporar caso y evaluar #296. |
| [#145 / ODBC148](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/145), ROLLBACK TO revierte todo | Falta reporte funcional específico; #32 sólo menciona tests omitidos. El parser local trata cualquier prefijo ROLLBACK como rollback completo (`IscConnection.cpp:1452`). Añadir reproducción transaccional antes de corregir. |
| [#110 / ODBC113](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/110), RowCount tras rollback a savepoint sin diagnóstico | Relacionado con #10/#41, pero el escenario no está descrito. Mantenerlo como regresión de savepoints/diagnósticos. |
| [#269](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/269), BLOB con Delphi RequestLive | Falta escenario de interoperabilidad específico. Requiere reproducción con Delphi/BDE; los tests genéricos de BLOB no lo cubren. |
| [#271](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/271), alias de nombre antiguo del driver | Falta solicitud local. Es una decisión de compatibilidad/instalador, separada de seguridad o cumplimiento ODBC. |
| [#316](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/316), descriptores y ABI | Parcialmente cubierto por #9/#38; faltan el llenado diferido y algunos campos. Vincular #317 y completar las regresiones. |
| [#299](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/299), stride de arrays | #24/#40 no detallan el stride cuando BufferLength es cero. Incorporar el caso concreto con #308. |
| [#175 / ODBC187](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/175), bulk inserta primera fila | Relacionado con #299, pero no asumir causa idéntica para SQLParamOptions y orden prepare/setter/execute. Probar ambos órdenes. |
| [#188 / ODBC202](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/188), GetConnectAttr | Cubierto por #11/#36; el fallo de longitud fue reproducido en la auditoría. |
| [#190 / ODBC207](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/190), GetData wide crash | Área cubierta por #7/#13/#39; falta demostrar que el caso histórico siga fallando en su plataforma. |
| [#200 / ODBC218](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/200), Azure/ADO.NET | No hay escenario específico local; no basta asociarlo con cualquier crash. Reproducir con ADO.NET y dataset grande antes de añadir un defecto confirmado. |
| [#197 / ODBC215](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/197), imported/exported keys internos | Faltan tareas específicas: ambos métodos siguen como stubs. SQLForeignKeys usa getCrossReference, que sí existe; no declarar por ello que toda la API ODBC de claves foráneas está ausente. |
| [#119 / ODBC122](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/119), TYPE_NAME corto | Verificar cierre o regresión, antes de duplicar: en este checkout TYPE_NAME/LOCAL_TYPE_NAME ya reservan 52 (`TypesResultSet.cpp:203,215`), no los 33/34 originales. |
| [#320](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/320), Unicode en driver 2.0.5 | Es un reporte legacy sobre otra versión; no asumir que #7 lo resuelve ni reproducirlo usando sólo Firebird 3. |
| [#246](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/246), actualizar release | Tarea de publicación histórica, no defecto nuevo del checkout; revalidar contra los releases antes de trasladarla. |
| [#287](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/287), plan vNext | Documento de planificación; enlazarlo, no convertirlo entero en un bug local. |
| [#312](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/312), orden rc2 | Útil para dependencias de PRs; no es otro defecto del driver. |

También hay correcciones descritas directamente en PRs sin un issue específico del fork: #292 (conversión numérica a VARCHAR en ejecuciones repetidas) y #319 (LOCKTIMEOUT bloqueado por una condición de versión). El segundo no es el mismo contrato que QUERY_TIMEOUT de #26: el código local comprueba `majorFb == 2` antes de incluir el timeout de locks, aunque este driver requiere Firebird 3+.

## PRs: qué adoptar y en qué orden

La [captura JSON](../../evidence/2026-12-20/data/community.json) conserva cada head SHA y los checks consultados. Los 14 PRs no draft tenían 10 checks exitosos cada uno, incluidos Windows/Linux y Valgrind. Esto acredita CI del autor sobre esa revisión, **no** una validación local de su integración ni ausencia de skips. No se aplicaron ni compilaron esas ramas en esta auditoría.

| PR | Recomendación y evidencia |
|---|---|
| [#303](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/303) | **Primera tanda.** Dos eliminaciones preservan los punteros del IRD; cuatro regresiones prueban prepare/execdirect/orden/reutilización. Corrige el hallazgo 9. |
| [#304](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/304) | **Primera tanda.** Getters de ocho atributos, con nueve round trips de prueba. Independiente de los cambios funcionales grandes. No soluciona por sí solo la implementación de esos atributos. |
| [#314](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/314) | **Primera tanda.** Separa keyset/rowset y agrega HY007; tres regresiones. Corrige un riesgo de escritura fuera del buffer de la aplicación, hallazgo 6. |
| [#302](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/302) | **Primera tanda.** Describe parámetros desde el snapshot de prepare, en vez del sqlvar mutado por conversiones. Cinco regresiones cubren NULL, rebind, reset y metadatos. Falta de issue específico en el fork; prioridad alta por pérdida silenciosa. |
| [#305](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/305) | **Después de #303.** Extiende pruebas de rowsets, layouts, cursors y catálogos. Incluye el defecto de offsets como caso pendiente; no confundir añadir el test con resolverlo. |
| [#315](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/315) | **Después de #303/#305.** Corrige desplazamiento por columna más offset base en ambos fetch paths y deja de usar el offset como contador. Corrige el hallazgo 7. |
| [#317](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/317) | **Después de #314.** Completa IRD/IPD, tipos datetime, tamaños y firmas Linux. Regresiones relevantes de 64 bits y metadatos. No resuelve todos los problemas de SQLCopyDesc, índices negativos o excepciones de #9/#27: no cerrar esos issues completos. |
| [#308](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/308) | **Adoptar junto con su cadena, ampliando cobertura.** Corrige stride cero y elección tardía del ejecutor; un usuario confirmó el arreglo en Linux. El fallback de tamaño sólo se aplica si sizeColumnExtendedFetch es cero: para tipos fijos ODBC ignora también BufferLength no cero. Agregar tamaños deliberadamente distintos de sizeof(T) y offsets de bytes no nulos. |
| [#310](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/310) | **Después de #308.** Respeta SQL_PARAM_IGNORE y estados. Revisar contador procesado, filas ignoradas y error intermedio junto con #313. |
| [#311](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/311) | **Después de #310.** Acumula row count y cambia capacidades a NO_BATCH/NO_SELECT en lugar de prometer resultados por conjunto que no expone. Incluye regresiones INSERT/UPDATE. |
| [#313](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/313) | **Completar la cadena #308→#310→#311→#313.** Restaura descriptor/conversor en catch(...), marca el conjunto fallido y rethrow. Regresión de error del servidor y reutilización. Evitar distribuir sólo #308: persistiría el puntero colgante del hallazgo 5. |
| [#292](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/292) | **Segunda tanda, prioridad alta.** Corrige snapshot de precisión, conversión wire/texto y NULL persistente. Incluye pruebas con procedimiento, DML y rebind. Probar junto con #302 porque ambos tocan descripción/conversión de parámetros; no sustituir ese ensayo por CI verde individual. |
| [#296](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/296) | **Segunda tanda.** El head actual distingue OCTETS por sqlcharset, maneja staging y contempla NULL→valor. Ocho regresiones cubren CHAR/VARCHAR OCTETS, tamaño insuficiente/excedente y destinos incorrectos. Revisar endianness y columnas de diferentes charsets. No equivale a implementar todo el mapeo SQL_GUID del driver. |
| [#319](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/319) | **Arreglo pequeño útil, pero falta regresión.** Retira tres condiciones majorFb==2 que impedían aplicar lock timeout en FB3+. Antes de adoptarlo, añadir dos conexiones con lock conflict, medir expiración con tolerancia y verificar NOWAIT/timeout cero sin bloquear indefinidamente. No hay tests añadidos en este PR. |
| [#291](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/291) | **No adoptar tal como está.** Draft; 4 checks Linux fallan, 5 Windows pasan; hay CHANGES_REQUESTED. Sigue leyendo/restaurando mediante wchar_t* y reduce caracteres no ASCII a su byte bajo. El [revisor señala expresamente los accesos pendientes](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/291#issuecomment-4283667546). Reescribir el codec y cubrir texto no ASCII, no sólo fixtures ASCII. |
| [#283](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/283) | **Mantener como referencia arquitectónica.** Draft/RFC, no mergeable y sin checks devueltos para su head. 604 archivos; retira escapes ODBC, UI de setup y DTC. La propia descripción pide no mergear. Extraer mejoras acotadas conservando funcionalidad y validación. |

Los diffs de PRs apilados incluyen los commits de sus padres. No aplicar cada diff completo como si fueran cambios independientes: se duplicarían pruebas y parches. Respetar la cadena o seleccionar los commits propios tras comprobar ancestros. Las recomendaciones dependen de los head SHA capturados; deben revalidarse si cambian.

## Validación que falta antes de adoptar

- Ejecutar cada tanda en un checkout separado, con regresiones nuevas activas y comparación contra la base: confirmar que el caso falla antes y pasa después.
- En arrays, cubrir tipos fijos con BufferLength cero, correcto e incorrecto, offsets en bytes, NULL, filas ignoradas, error intermedio y reutilización.
- En rowsets, cubrir ambos fetch paths, binding por filas/columnas, offsets no nulos, último bloque parcial y sentinelas alrededor de los buffers.
- En descriptores, comprobar campos y anchos completos, copia independiente y lecturas antes/después de bind/execute; no sólo SQL_DESC_COUNT.
- En Unicode, usar SQLWCHAR con texto no ASCII, longitudes explícitas sin terminador y entradas inmutables, más ASan en Linux. Para #319, añadir una regresión real de contención.

La suite local de referencia ya ejecutó 222 casos y omitió 166 antes de corregir tests. Las modificaciones posteriores de tests y sus resultados están documentadas en la auditoría principal; no alteran la evidencia de CI de las ramas de la comunidad.

La suite corregida ejecutó 490 casos: 309 aprobados, 158 omitidos y 23 fallos. Las regresiones aportan escenarios concretos de LOG, LENGTH, DAYOFYEAR y DATABASE que no aparecen como issues específicos en los 52 cuerpos revisados del fork; completan la evidencia de capacidades incorrectas de #25/#42. La búsqueda en upstream no encontró un issue titulado/específico claro para estos mismos cuatro casos; esto no garantiza que no estén mencionados dentro del plan #287 o discusiones históricas. La longitud de SQLNativeSqlW y el ancho de OCTET_LENGTH complementan #7/#9/#38. Conviene registrar o enlazar estos escenarios concretos al plan de corrección, evitando otra entrada genérica de "ODBC incompleto". No se publicaron issues nuevos.
