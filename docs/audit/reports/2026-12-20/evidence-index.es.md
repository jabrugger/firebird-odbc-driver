[English](evidence-index.md) | **Español**

# Evidencia de la auditoría, 2026-12-20

Evidencia en texto de la [auditoría](audit.es.md) y de la
[revisión comunitaria](community.es.md). No se incluye ninguna base,
DLL, credencial de servidor externo ni árbol de compilación.

La suite original aprobó 222 casos y omitió 166. La corregida aprobó 309, omitió 158
y falló 23 casos, que representan seis defectos del contrato ODBC, usando la misma
DLL Release y una base embebida UTF8 aislada de Firebird 3.0.10.

## Reproducir en Windows

Compilar el driver y las pruebas, y ejecutar:

```powershell
python tests/run_isolated_audit.py `
  --firebird-home 'C:\Program Files\Firebird\Firebird_3_0' `
  --build-dir build-audit `
  --ctest 'C:\path\to\ctest.exe'
```

El runner crea una base nueva bajo el directorio de compilación y un DSN de usuario
temporal apuntando a la DLL compilada. No reemplaza un DSN existente ni un driver
instalado, ni detiene un servicio de Firebird. El DSN se elimina al salir; la base,
el JUnit, el log y el resumen quedan en un directorio único de audit-runs. La
contraseña de ejemplo, solo embebida, no es una credencial para un servidor externo.
CTest devuelve 8 mientras fallen las regresiones activas. El runner se validó en una
segunda base nueva y reprodujo el mismo resultado 309/158/23.

`ctest-corrected-final.*` conserva la suite corregida. `ctest-utf8.*` y
`gtest-utf8.*` conservan la línea base. `skip-reasons.json` explica las 166 omisiones
originales. `initial-no-connection-*` registra la ejecución anterior sin base, que no
es validación de integración. `runner-validation.json` registra la validación
independiente, sobre una base nueva, del runner publicado.

`audit_smoke.py --driver C:\path\to\FirebirdODBC.dll` verifica atributos sin
conectarse. `probe.py --build-dir build-audit --database C:\path\to\audit.fdb
--dsn <nombre>` verifica un DSN de auditoría existente. Usar --firebird-home para
elegir el cliente y AUDIT_DIRECT_DRIVER=1 para saltear el Driver Manager. Los
resultados archivados del probe distinguen los conteos ANSI y Unicode directos.

Los manifiestos JSON de la raíz conservan SHA256, nombres de pruebas y las revisiones
y checks de los PR comunitarios. Los archivos fechados son capturas históricas, no el
estado actual de la CI de upstream.
