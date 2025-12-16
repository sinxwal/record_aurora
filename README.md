# record AuroraOS

AuroraOS specific implementation for record package called by record_platform_interface.

# This plugin for flutter_aurora >= 3.32.7
* supported codecs wav, pcm, opus

## Add to ./aurora/main.cpp
```c++

#include <flutter/flutter_aurora.h>
#include <flutter/flutter_compatibility_qt.h>  // <- Add for Qt
#include "generated_plugin_registrant.h"

int main(int argc, char* argv[]) {
    aurora::FlutterApp app(argc, argv);
    aurora::EnableQtCompatibility();                              // Enable Qt
    return app.exec();
}


```

## Add to ./aurora/desktop/<app_name>.desktop `Permissions=Microphone`
```
[Desktop Entry]
Type=Application
Name=record_example
Comment=A new Flutter project.
Icon=com.llfbandit.record_example
Exec=/usr/bin/com.llfbandit.record_example
X-Nemo-Application-Type=silica-qt5

[X-Application]
Permissions=Microphone
OrganizationName=com.llfbandit
ApplicationName=record_example
```