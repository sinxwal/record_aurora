# GL_TEXTURE_2D vs GL_TEXTURE_EXTERNAL_OES

Сравнение двух texture target'ов OpenGL ES в контексте Flutter, Aurora, видео и platform texture path.

| Критерий | `GL_TEXTURE_2D` | `GL_TEXTURE_EXTERNAL_OES` |
|---|---|---|
| Что это | Обычная 2D-текстура OpenGL ES | External texture из расширения `GL_OES_EGL_image_external` |
| Основной сценарий | Картинки, offscreen render, FBO, engine textures | Камера, видеодекодер, `SurfaceTexture`, platform video pipeline |
| Кто владеет данными | Приложение или движок | Внешний producer |
| Создание | `glGenTextures` + `glBindTexture(GL_TEXTURE_2D, ...)` | `glGenTextures` + `glBindTexture(GL_TEXTURE_EXTERNAL_OES, ...)`, но источник данных обычно внешний |
| Заполнение пикселями | `glTexImage2D`, `glTexSubImage2D` | Обычно не через `glTexImage2D`; кадры приходят извне |
| Рендер в текстуру | Да, типичный путь | Обычно не тот путь |
| Подключение к FBO | Да, стандартный сценарий через `glFramebufferTexture2D(..., GL_TEXTURE_2D, ...)` | Обычно не используется как обычный FBO color attachment |
| Шейдерный sampler | `sampler2D` | `samplerExternalOES` |
| Нужна GLSL extension | Нет | Да, обычно `#extension GL_OES_EGL_image_external : require` |
| Mipmap | Обычный поддерживаемый путь | Обычно ограничено или не используется |
| Wrap/filter | Обычные правила OpenGL ES | Часто есть ограничения |
| Zero-copy video path | Обычно нет | Часто да |
| Платформенная зависимость | Более универсальный путь | Более платформенно-зависимый путь |
| Типичный сценарий во Flutter Aurora | Да | В текущем локальном Aurora texture example не используется |

## Пример шейдера для GL_TEXTURE_2D

```glsl
uniform sampler2D uTex;
vec4 color = texture2D(uTex, uv);
```

## Пример шейдера для GL_TEXTURE_EXTERNAL_OES

```glsl
#extension GL_OES_EGL_image_external : require
uniform samplerExternalOES uTex;
vec4 color = texture2D(uTex, uv);
```

## Короткий вывод

- Если приложение само создает текстуру, само рендерит в нее и потом отдает во Flutter, обычно это `GL_TEXTURE_2D`.
- Если кадры приходят из камеры, декодера или другого внешнего источника без обычной загрузки через `glTexImage2D`, это чаще `GL_TEXTURE_EXTERNAL_OES`.
- В текущем `record_aurora` texture path вообще не используется.
- В локальном Aurora texture example используется именно `GL_TEXTURE_2D`.
