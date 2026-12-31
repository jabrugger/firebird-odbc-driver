[English](usage.md) | **Español**

# Uso del driver

Los parámetros de una conexión están descritos en el [README](../README.es.md#parámetros-de-la-cadena-de-conexión). Las opciones de la ventana de configuración son esos mismos parámetros.

## Conexión

Con un origen de datos, o sin él:

```
DSN=miBase;UID=usuario;PWD=clave
DRIVER=Firebird ODBC Driver;DBNAME=servidor:C:\datos\mi.fdb;UID=usuario;PWD=clave;CHARSET=UTF8
```

Primero valen los atributos de la cadena de conexión. Lo que falta se toma del `FILEDSN` o del `DSN`.

### Registrar el driver en Linux

Agregalo a `odbcinst.ini`, y el origen de datos a `odbc.ini`:

```ini
# odbcinst.ini
[Firebird ODBC Driver]
Description = Firebird ODBC driver
Driver      = /usr/local/lib/libOdbcFb.so

# odbc.ini
[miBase]
Driver       = Firebird ODBC Driver
Dbname       = localhost:/datos/mi.fdb
CharacterSet = UTF8
```

## Contraseñas

La contraseña guardada en un origen de datos queda en una forma reversible: quien pueda leer el origen de datos puede recuperarla. Si eso importa, dejala vacía y dala al conectar.

## Transacciones

Cada conexión tiene una transacción. Con autocommit activado, que es lo predeterminado, cada sentencia se confirma por separado.

| `SQL_ATTR_TXN_ISOLATION` | Transacción de Firebird |
|---|---|
| `SQL_TXN_READ_COMMITTED` (predeterminado) | Read committed, record version |
| `SQL_TXN_READ_UNCOMMITTED` | Read committed, no record version |
| `SQL_TXN_REPEATABLE_READ` | Snapshot |
| `SQL_TXN_SERIALIZABLE` | Snapshot table stability: bloquea tablas enteras |

Quienes leen y quienes escriben no se bloquean entre sí, salvo con table stability. Dos transacciones que cambian el mismo registro entran en conflicto: la segunda espera, o falla enseguida con `NOWAIT=Y`. `LOCKTIMEOUT` limita la espera.

### Una transacción sobre varias bases

Desactivá autocommit y, antes de hacer otra cosa en cada conexión:

```c
SQLSetConnectAttr(dbc, 4000, (SQLPOINTER)1, 0);   /* entra en la transacción compartida */
```

Después terminala con `SQLEndTran` sobre el entorno; Firebird la confirma en dos fases. El valor 0 sale de ella. Pueden participar hasta 16 conexiones, y no puede entrar una que ya haya iniciado su transacción.

## Hilos

Con `SAFETHREAD=Y`, lo predeterminado, las conexiones y sentencias se pueden usar desde varios hilos: las llamadas sobre una misma conexión se ejecutan una después de otra. Para trabajar en paralelo, usá una conexión por hilo.

`SAFETHREAD=N` quita esa protección. Usalo solo si ninguna conexión se usa nunca desde dos hilos.

## Cursores

Hay cursores de solo avance y estáticos. Un cursor keyset o dinámico se comporta como estático: no muestra los cambios hechos después de abrirlo. El estático guarda sus filas en memoria, así que para resultados grandes conviene el de solo avance.

`SQLSetPos` no puede insertar, modificar ni borrar filas (`HYC00`). Usá sentencias SQL. Con un cursor estático, `SQL_REFRESH` vuelve a escribir las filas en las columnas enlazadas, sin leer los cambios de la base.

Leer varias filas por llamada (`SQL_ATTR_ROW_ARRAY_SIZE`) y enviar varios juegos de parámetros por llamada (`SQL_ATTR_PARAMSET_SIZE`) es más rápido que ir de a uno.

## Procedimientos almacenados

`{call MIPROC(?, ?)}` sirve para los dos tipos de procedimientos. El driver usa `SELECT * FROM MIPROC(...)` si el procedimiento devuelve filas con `SUSPEND`, y `EXECUTE PROCEDURE` si no. También podés escribir vos cualquiera de las dos sentencias.

## Arrays

Una columna de tipo array se lee y se escribe como texto: `{1,2,3}` o `{'a','b','c'}`. Un apóstrofo dentro de un elemento se duplica. Los elementos que no se dan quedan en cero o en texto vacío.

## Clarion

Clarion puede trabajar con tablas y campos cuyos nombres mezclan mayúsculas y minúsculas:

1. Creá el origen de datos con las tres opciones de *Identificadores* marcadas.
2. Importá las tablas al diccionario desde el origen ODBC. Todavía no las abras en una aplicación.
3. En el *External Name* de cada campo, escribí su nombre entre comillas, por ejemplo `"Order_Number"`.

En el SQL que escribas vos, poné esos nombres entre comillas dobles.

Dejá marcada la opción *Seguro con hilos*: las aplicaciones Clarion usan varios hilos.

## Idiomas de las ventanas

Las ventanas de configuración, de conexión y «Acerca de», y los mensajes de la configuración, salen en el idioma del formato regional de Windows: inglés, español, italiano, ruso, ucraniano, alemán, francés, portugués (de Brasil), indonesio, chino (simplificado), japonés, hindi, bengalí, árabe y urdu. El árabe y el urdu se disponen de derecha a izquierda. En otros idiomas salen en inglés, igual que las ventanas de *Servicios* y los mensajes de Firebird.

El alemán, francés, portugués, indonesio, chino, japonés, hindi, bengalí, árabe y urdu se tradujeron con un asistente de IA (Claude) y **ningún hablante nativo los revisó**. Las correcciones son bienvenidas, como issue o pull request: los textos de la configuración y de «Acerca de» están en [OdbcJdbcSetup/res](../OdbcJdbcSetup/res), y los de la ventana de conexión en [Res](../Res), un archivo por idioma.

---

Esta guía reemplaza al archivo de ayuda de las versiones anteriores, de Vladimir Tsvigun, Paul Beach y Paul Reeves. Las notas sobre Clarion son de Jorge Andrés Brugger, Vernon Godwin y Vladimir Tsvigun.
