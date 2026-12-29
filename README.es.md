[English](README.md) | **Español**

# firebird-odbc-driver

Driver ODBC de Firebird para Firebird 3.0 y posteriores.

Este es un fork comunitario mantenido por [Jorge Andrés Brugger](https://github.com/jabrugger). No es un
release oficial de la Firebird Foundation. Ver [CREDITS.es.md](CREDITS.es.md) para conocer a las personas que escribieron el driver.

Ver la [matriz de compatibilidad del fork](docs/firebird-matrix.es.md) para los resultados de las
pruebas con Firebird 3.0.15, 4.0.8 y 5.0.5, en Windows y Linux, y lo que queda sin cubrir.

[![Build and Test](https://github.com/jabrugger/firebird-odbc-driver/actions/workflows/build-and-test.yml/badge.svg)](https://github.com/jabrugger/firebird-odbc-driver/actions/workflows/build-and-test.yml)

## Descargas

Notas de versión: [4.0.0-rc1](docs/releases/v4.0.0-rc1.es.md) (todavía sin publicar).

El último release se descarga desde la página de [GitHub Releases](https://github.com/jabrugger/firebird-odbc-driver/releases).

| Plataforma | Archivos |
|------------|----------|
| Windows x64 | instalador `.exe` (también actualiza instalaciones 3.0.x y 3.5.0), archivo `.zip` |
| Linux x64 | archivo `.tar.gz` |

## Parámetros de la cadena de conexión

Transacciones, hilos, cursores, procedimientos, arrays y Clarion están en [Uso del driver](docs/usage.es.md).

### Parámetros obligatorios

| Parámetro | Alias | Descripción | Ejemplo |
|-----------|-------|-------------|---------|
| **DRIVER** | - | Nombre del driver ODBC | `Firebird ODBC Driver` |
| **DBNAME** | DATABASE | Ruta o alias de la base de datos | `localhost:C:\data\mydb.fdb` |

### Parámetros de autenticación

| Parámetro | Alias | Descripción | Valor por defecto |
|-----------|-------|-------------|-------------------|
| **UID** | USER | Usuario de la base de datos | (ninguno) |
| **PWD** | PASSWORD | Contraseña de la base de datos | (ninguno) |
| **ROLE** | - | Rol SQL a asumir | (ninguno) |

### Parámetros opcionales

| Parámetro | Alias | Descripción | Valores | Por defecto |
|-----------|-------|-------------|---------|-------------|
| **DSN** | - | Nombre del origen de datos | Cualquier DSN válido | (ninguno) |
| **CHARSET** | - | Juego de caracteres de la conexión | `UTF8`, `WIN1252`, `ISO8859_1`, `NONE`, etc. | `NONE` |
| **CLIENT** | - | Ruta a la biblioteca cliente de Firebird | Ruta absoluta, ruta relativa (primero desde la carpeta de la aplicación) o nombre de la biblioteca. Con Firebird embebido conviene indicarlo | (autodetectada) |
| **DIALECT** | - | Dialecto SQL | `1` o `3` | `3` |
| **READONLY** | - | Transacciones de solo lectura | `Y` o `N` | `N` |
| **NOWAIT** | - | Resolución de bloqueos sin espera | `Y` o `N` | `N` |
| **TIMEOUT** | - | Timeout de conexión (segundos) | Entero | `0` (deshabilitado) |
| **QUOTED** | QUOTEDIDENTIFIER | Permitir identificadores entre comillas | `Y` o `N` | `Y` |
| **SENSITIVE** | SENSITIVEIDENTIFIER | Identificadores sensibles a mayúsculas | `Y` o `N` | `N` |
| **AUTOQUOTED** | AUTOQUOTEDIDENTIFIER | Entrecomillar identificadores automáticamente | `Y` o `N` | `N` |
| **USESCHEMA** | USESCHEMAIDENTIFIER | Modo de manejo de esquemas | `0`, `1`, `2` | `0` |
| **LOCKTIMEOUT** | - | Timeout de bloqueo de transacciones | Entero (segundos) | (ninguno) |
| **SAFETHREAD** | - | Operaciones seguras entre hilos | `Y` o `N` | `Y` |
| **PAGESIZE** | - | Tamaño de página (solo al crear) | `4096`, `8192`, `16384` | `8192` |
| **ENABLECOMPATBIND** | - | Habilitar bindings compatibles | `Y` o `N` | `Y` |
| **SETCOMPATBIND** | - | Modo de binding de compatibilidad | Cadena compat de Firebird | (ninguno) |
| **ENABLEWIRECOMPRESSION** | - | Compresión del protocolo de red | `Y` o `N` | `N` |

### Detalle de parámetros

#### DBNAME / DATABASE
Indica la ubicación de la base de datos. Admite varios formatos:

- **Local**: `C:\data\mydb.fdb` o `/var/lib/firebird/mydb.fdb`
- **Remota**: `servidor:/ruta/a/db.fdb` o `servidor:C:\ruta\a\db.fdb`
- **TCP/IP con IP**: `192.168.1.100:/ruta/a/db.fdb`
- **Puerto propio**: `servidor/3051:/ruta/a/db.fdb`
- **Alias**: `myalias` (definido en el `databases.conf` de Firebird)

#### CLIENT

La biblioteca indicada se ejecuta dentro de la aplicación: no acepte cadenas de
conexión ni DSN de archivo de origen no confiable.

#### CHARSET
Define la codificación de caracteres de la conexión. Valores habituales:
- `UTF8` - Unicode (recomendado para programas nuevos)
- `WIN1252` - Europa occidental (Windows)
- `WIN1251` - Cirílico
- `ISO8859_1` - Latin-1
- `NONE` - Sin traducción de caracteres (por defecto)

#### DIALECT
El dialecto SQL controla el comportamiento del parser:
- `3` - Modo moderno Firebird/InterBase 6+ (recomendado)
- `1` - Modo de compatibilidad InterBase 5 (obsoleto)

#### USESCHEMA
Controla el manejo de nombres de esquema:
- `0` - Devolver NULL en el campo SCHEMA (por defecto)
- `1` - Quitar SCHEMA de las consultas SQL
- `2` - Soporte completo de SCHEMA

#### QUOTED / SENSITIVE / AUTOQUOTED
Opciones de manejo de identificadores:
- **QUOTED=Y**: permite identificadores entre comillas (p. ej., `"MyTable"`)
- **SENSITIVE=Y**: los identificadores distinguen mayúsculas
- **AUTOQUOTED=Y**: entrecomilla automáticamente todos los identificadores

#### SAFETHREAD
- `Y` - Manejo de conexiones seguro entre hilos (por defecto, recomendado)
- `N` - Sin protección entre hilos (solo para aplicaciones de un hilo)

## Compilar desde el código fuente

### Requisitos

Instalar [PowerShell](https://github.com/PowerShell/PowerShell) (v7+) y ejecutar:

```powershell
./install-prerequisites.ps1
```

Esto instala los módulos de PowerShell necesarios ([InvokeBuild](https://github.com/nightroman/Invoke-Build) y [PSFirebird](https://github.com/fdcastel/PSFirebird)).

En Linux también se necesita el paquete de desarrollo de unixODBC:

```bash
sudo apt-get install unixodbc unixodbc-dev
```

### Compilación

```powershell
Invoke-Build build -Configuration Release
```

Ejecuta CMake para configurar y compilar el driver. El resultado es:
- **Windows**: `build/Release/FirebirdODBC.dll`
- **Linux**: `build/libOdbcFb.so`

### Pruebas

```powershell
Invoke-Build test -Configuration Release
```

Compila el driver, descarga Firebird 5.0, crea las bases de prueba, registra el driver ODBC y ejecuta la suite completa con varias configuraciones de juego de caracteres.

### Tareas disponibles

| Tarea | Descripción |
|-------|-------------|
| `build` | Compilar el driver y las pruebas (por defecto) |
| `test` | Compilar, instalar el driver, crear bases de prueba y probar |
| `install` | Registrar el driver ODBC en el sistema |
| `uninstall` | Quitar el registro del driver ODBC |
| `clean` | Borrar el directorio de compilación |

### Alternativa: Visual Studio

Después de `cmake -B build` se puede abrir `build/firebird-odbc-driver.sln` con Visual Studio 2022 o posterior.

## Desarrollo y comentarios

- Este fork: https://github.com/jabrugger/firebird-odbc-driver/issues
- Upstream: https://github.com/FirebirdSQL/firebird-odbc-driver
