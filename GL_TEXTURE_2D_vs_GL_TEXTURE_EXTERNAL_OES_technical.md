# GL_TEXTURE_2D vs GL_TEXTURE_EXTERNAL_OES: Technical Notes

Техническое сравнение texture path'ов OpenGL ES в контексте Android, `SurfaceTexture`, `EGLImage` и Flutter texture registrar.

## 1. Базовая разница

### `GL_TEXTURE_2D`

Это обычная 2D-текстура OpenGL ES.

Типичный путь:

1. `glGenTextures`
2. `glBindTexture(GL_TEXTURE_2D, tex)`
3. Заполнение через:
   - `glTexImage2D`
   - `glTexSubImage2D`
   - или рендеринг в FBO
4. Использование в шейдере через `sampler2D`

Это путь, когда приложением полностью контролируются:

- выделение памяти
- формат
- обновление пикселей
- lifecycle текстуры

### `GL_TEXTURE_EXTERNAL_OES`

Это специальный texture target из расширения:

- `GL_OES_EGL_image_external`

Он предназначен для случаев, когда изображение приходит из внешнего producer-а:

- camera pipeline
- video decoder
- `SurfaceTexture`
- аппаратный media stack

Типичный путь:

1. `glGenTextures`
2. `glBindTexture(GL_TEXTURE_EXTERNAL_OES, tex)`
3. Producer пишет кадры не через `glTexImage2D`, а через платформенный буферный механизм
4. Шейдер читает через `samplerExternalOES`

## 2. Сравнительная таблица

| Критерий | `GL_TEXTURE_2D` | `GL_TEXTURE_EXTERNAL_OES` |
|---|---|---|
| Тип ресурса | Обычная 2D-текстура | Внешняя текстура из platform media pipeline |
| Основной API путь | `glTexImage2D`, `glTexSubImage2D`, FBO | `SurfaceTexture`, decoder output, camera output |
| Типичный sampler | `sampler2D` | `samplerExternalOES` |
| Нужна GLSL extension | Нет | Да |
| Создание пикселей | Сам код приложения | Внешний producer |
| FBO render target | Да | Обычно не используется как обычный render target |
| Mipmap path | Нормальный | Обычно не основной путь |
| Совместимость | Более общая | Более платформенно-специфичная |
| Типичный video zero-copy путь | Нет | Да, часто именно для этого и используется |

## 3. Android: где появляется SurfaceTexture

На Android `SurfaceTexture` это мост между producer-ом кадров и OpenGL texture.

Обычная схема такая:

1. Создается `SurfaceTexture`, привязанная к GL texture
2. Эта texture обычно target'ится как `GL_TEXTURE_EXTERNAL_OES`
3. Из `SurfaceTexture` получают `Surface`
4. В этот `Surface` пишет:
   - камера
   - `MediaCodec`
   - другой producer
5. В GL коде вызывается `updateTexImage()`
6. Шейдер читает кадр через `samplerExternalOES`

То есть `SurfaceTexture` не просто "картинка", а consumer для очереди графических буферов.

## 4. SurfaceTexture и zero-copy

Короткий ответ: **обычно да, но не как абсолютная гарантия на все случаи**.

Правильнее формулировать так:

- `SurfaceTexture` обычно используется для **минимизации копирований**
- в типичном Android video path это считается **zero-copy or near-zero-copy path**
- но фактическое наличие копий зависит от:
  - GPU/driver
  - producer-а
  - pixel format
  - compositor/media stack
  - конкретного устройства

То есть:

- на архитектурном уровне `SurfaceTexture + GL_TEXTURE_EXTERNAL_OES` это именно путь ради zero-copy
- на практике нельзя обещать "никогда ни одной копии" без знания драйвера и pipeline

Поэтому наиболее точная фраза:

> `SurfaceTexture` обычно используется как zero-copy friendly path для камеры и видео, но фактическая реализация зависит от платформы и драйвера.

## 5. Где тут EGLImage

`EGLImage` это механизм шаринга image/resource между разными подсистемами:

- OpenGL ES
- media stack
- platform buffers
- иногда Vulkan/decoder/display stack, если платформа это поддерживает

Практически:

- producer может писать в buffer
- buffer может быть обернут или экспортирован как `EGLImage`
- GL может использовать его как texture resource
- `GL_TEXTURE_EXTERNAL_OES` часто живет рядом с этой моделью шаринга

Важно:

- `GL_TEXTURE_EXTERNAL_OES` и `EGLImage` не одно и то же
- но они часто встречаются в одном pipeline

Упрощенно:

- `EGLImage` = способ представить общий image resource
- `GL_TEXTURE_EXTERNAL_OES` = способ читать внешний image в шейдере

## 6. Flutter texture registrar

Во Flutter native texture попадает через texture registrar.

Общая идея:

1. Native side регистрирует texture
2. Flutter получает `textureId`
3. Dart рисует `Texture(textureId: ...)`
4. Native side сообщает Flutter, что пришел новый кадр

На Aurora это видно в `texture_registrar_api.h`, где есть два типа:

- `kFA_TextureType_PixelBuffer`
- `kFA_TextureType_OpenGLTexture`

То есть Flutter сам по себе не требует именно `GL_TEXTURE_EXTERNAL_OES`.
Он требует texture source, который embedder умеет отрисовать как external texture.

## 7. Flutter + Android texture path

На Android типичный video/camera plugin path часто такой:

1. Native создает `SurfaceTexture`
2. Flutter/engine получает texture entry
3. Native producer пишет в `Surface`
4. Flutter показывает это как `Texture(textureId: ...)`

Внутри такого пути `GL_TEXTURE_EXTERNAL_OES` очень типичен.

## 8. Flutter + Aurora texture path

В локальном Aurora example используется другой путь:

1. Native side создает обычные `GL_TEXTURE_2D`
2. Рендерит в них через FBO
3. Через Aurora texture registrar отдает `textureId`
4. Flutter рисует это как `Texture(...)`

То есть:

- Flutter UI API тот же
- а underlying native texture path другой

## 9. Практический вывод

### Когда выбирать `GL_TEXTURE_2D`

Когда:

- ты сам генерируешь содержимое
- рендеришь в FBO
- контролируешь memory/layout
- нужен обычный универсальный GL path

### Когда выбирать `GL_TEXTURE_EXTERNAL_OES`

Когда:

- кадры приходят из камеры
- кадры приходят из decoder-а
- нужен platform media pipeline
- важен zero-copy friendly путь

## 10. Ответ на вопрос про SurfaceTexture

Да, `SurfaceTexture` обычно рассматривается как **zero-copy friendly механизм**, и именно ради этого он чаще всего и используется.

Но строго технически корректный ответ такой:

- **чаще всего это zero-copy или близкий к zero-copy путь**
- **абсолютной гарантии отсутствия копий без учета драйвера/железа нет**

Самая практичная формулировка:

> `SurfaceTexture` на Android обычно используется как эффективный zero-copy path между camera/media pipeline и GPU texture sampling через `GL_TEXTURE_EXTERNAL_OES`.
