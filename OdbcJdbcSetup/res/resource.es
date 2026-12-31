// Modified by Jorge Andrés Brugger, 2026-12-31: texts of the About window and of the Close button.
 0x040a , 
{
IDS_DLG_TITLE_SETUP, // "Firebird ODBC Setup"
	"Configuración de ODBC Firebird"
,
IDS_BUTTON_FIND_FILE, // "Browse"
	"Examinar"
,
IDS_CHECK_READ, // "read (default write)"
	"Solo lectura"
,
IDS_CHECK_NOWAIT, // "nowait (default wait)"
	"No esperar los bloqueos"
,
IDS_BUTTON_OK, // "OK"
	"Aceptar"
,
IDS_BUTTON_CANCEL, // "Cancel"
	"Cancelar"
,
IDS_STATIC_DSN, // "Data Source Name (DSN)"
	"Nombre del origen de datos (DSN)"
,
IDS_STATIC_DESCRIPTION, // "Description"
	"Descripción"
,
IDS_STATIC_DATABASE, // "Database"
	"Base de datos"
,
IDS_STATIC_ACCOUNT, // "Database Account"
	"Usuario"
,
IDS_STATIC_PASSWORD, // "Password"
	"Contraseña"
,
IDS_STATIC_DRIVER, // "Driver"
	"Controlador"
,
IDS_STATIC_ROLE, // "Role"
	"Rol"
,
IDS_STATIC_CHARSET, // "Character Set"
	"Juego de caracteres"
,
IDS_GROUPBOX_OPTIONS, // "Options"
	"Opciones"
,
IDS_GROUPBOX_INIT_TRANSACTION, // "Initializing transaction"
	"Transacciones"
,
IDS_STATIC_CLIENT, // "Client"
	"Biblioteca cliente (opcional)"
,
IDS_GROUPBOX_DIALECT, // "Dialect"
	"Dialecto"
,
IDS_GROUPBOX_EXT_PROPERTY, // "Extended identifier properties"
	"Identificadores"
,
IDS_CHECK_QUOTED, // "quoted identifiers"
	"Permitir identificadores entre comillas"
,
IDS_CHECK_SENSITIVE, // "sensitive identifier"
	"Distinguir mayúsculas y minúsculas" 
,
IDS_CHECK_AUTOQUOTED, // "autoquoted identifier"
	"Poner las comillas automáticamente"
,
IDS_BUTTON_TEST_CONNECTION, // "Test connection"
	"Probar conexión"
,
IDS_BUTTON_HELP_ODBC, // "Help"
	"Ayuda"
,
IDS_DLG_TITLE_FINDFILE_DATABASE, // "Select Firebird database"
	"Seleccionar base de datos Firebird"
,
IDS_DLG_TITLE_FINDFILE_CLIENT, // "Select Firebird client"
	"Seleccionar cliente Firebird"
,
IDS_MESSAGE_01, // "Connection successful!"
	"¡Conexión satisfactoria!"
,
IDS_MESSAGE_02, // "Connection failed!"
	"¡Conexión fallida!"
,
IDS_ERROR_MESSAGE_01, // "Unable to connect to data source: library '%s' failed to load"
	"Imposible conectar al origen de datos: no se pudo cargar la biblioteca '%s'"
,
IDS_ERROR_MESSAGE_02, // "Unable to connect to data source %s: can't find entrypoint 'createConnection'"
	"Imposible conectar al origen de datos %s: no se pudo encontrar el punto de entrada 'createConnection'"
,
IDS_ERROR_MESSAGE_03, // " Unable to load %s Library : can't find ver. %s "
	" No se pudo cargar la biblioteca %s: imposible encontrar la versión %s "
,
IDS_ERROR_MESSAGE_04, // "Invalid driver name"
	"Nombre de controlador no válido"
,
IDS_ERROR_MESSAGE_05, // "Install Driver Failed"
	"La instalación del controlador ha fallado"
,
IDS_ERROR_MESSAGE_06, // " ERROR!\nPlease, use regsvr32.exe .\\OdbcFb.dll"
	" ¡ERROR!\n Por favor utilice regsvr32.exe .\\OdbcFb.dll"
,
IDS_ERROR_MESSAGE_07, // "Config Install"
	"Configuración de Instalación"
,
IDS_ERROR_MESSAGE_08, // "Config Uninstall"
	"Configuración de Desinstalación"
,
IDS_ERROR_MESSAGE_09, // "Uninstall Driver"
	"Desinstalar Controlador"
,
IDS_ERROR_MESSAGE_10, // "GetSystemDirectory"
	"Error al utilizar la función GetSystemDirectory"
,
IDS_ERROR_MESSAGE_11, // "DeleteFile"
	"Error al utilizar la función DeleteFile"
,
IDS_ERROR_MESSAGE_12, // "Format message failed %d\n"
	"Formateo de mensaje fallido: %d\n"
,
IDS_ERROR_MESSAGE_13, // "%s (%s, %s) failed with %d\n%s\n"
	"%s (%s, %s). Motivo: %d\n%s\n"
,
IDS_ERROR_MESSAGE_14, // "%s (%s) failed with %d\n%s\n"
	"%s (%s). Motivo: %d\n%s\n"
,
IDS_ERROR_MESSAGE_15, // "CopyFile"
	"Error al utilizar la función CopyFile"
,
IDS_ERROR_MESSAGE_17, // "Config DSN"
	"Config DSN"
,
IDS_ERROR_MESSAGE_18, // "Invalid characters are included in the data source name: []{}(),;?*=!@\\"
	"Caracteres no válidos en el nombre del origen de datos: []{}(),;?*=!@\\"
,
IDS_ERROR_MESSAGE_19, // "Create database '%s' failed"
	"Ha fallado la creación de la base de datos '%s'"
,
IDS_ERROR_MESSAGE_20, // "Open database '%s' failed"
	"No fue posible abrir la base de datos '%s'"
,
IDS_BUTTON_SERVICES, // "Services"
	"Servicios"
,
IDS_USESCHEMA_NULL, // "Set null field SCHEMA"
	"Dejar vacío el esquema"
,
IDS_USESCHEMA_DEL, // "Remove SCHEMA from SQL query"
	"Quitar el esquema del SQL"
,
IDS_USESCHEMA_FULL, // "Use full SCHEMA"
	"Usar el esquema"
,
IDS_STATIC_LOCKTIMEOUT, // "lock timeout"
	"Espera máxima, en segundos"
,
IDS_CHECK_SFTHREAD, // "safe thread"
	"Seguro con hilos (recomendado)"
,
IDS_BUTTON_CLOSE,
	"Cerrar"
,
IDS_CHECK_COMPAT_MODE,
	"Compatibilidad con tipos de Firebird 4+"
,
IDS_CHECK_WIRE_COMPRESSION,
	"Comprimir el tráfico de red"
,
IDS_CHECK_COMPAT_ON, // "Enabled"
	"Activada"
,
IDS_BUTTON_ABOUT,
	"Acerca de"
,
IDS_ABOUT_PROJECT,
	"Un controlador del proyecto Firebird."
,
IDS_ABOUT_ORIGIN,
	"Derivado del código original de James A. Starkey para IBPhoenix.\nLos derechos de autor son de sus autores."
,
IDS_ABOUT_LICENSE,
	"Licencia: Initial Developer's Public License (IDPL)."
,
IDS_ABOUT_MAINTAINER,
	"Fork comunitario no oficial, mantenido por %s."
,
IDS_BUTTON_CREDITS,
	"Créditos (CREDITS.md)"
,
IDS_ABOUT_FORK_PAGE,
	"Página de este fork:"
}
