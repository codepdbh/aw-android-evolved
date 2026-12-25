# Estado del port

Cada línea dice qué se comprobó y cómo. Lo que no se ha probado, lo dice.

| Parte | Estado |
|---|---|
| Ejecutables del disco USA/Europa | Verificados por SHA-256 con `tools/check_aw_xex.py` |
| App propia (`com.androidevolved.aw`) | En construcción |
| Redmi Note 8 (Adreno 610) | Sin probar todavía. Su driver de fábrica (512.502) no tiene descriptor indexing: necesita Turnip |
| Mali, PowerVR, Xclipse | Sin probar: no hay dispositivos |
