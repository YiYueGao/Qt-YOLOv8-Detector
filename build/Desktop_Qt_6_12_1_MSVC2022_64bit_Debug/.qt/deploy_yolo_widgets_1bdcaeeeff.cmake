include("D:/learning/Qt/yolo_widgets/build/Desktop_Qt_6_12_1_MSVC2022_64bit_Debug/.qt/QtDeploySupport.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/yolo_widgets-plugins.cmake" OPTIONAL)
set(__QT_DEPLOY_I18N_CATALOGS "qtbase")

qt6_deploy_runtime_dependencies(
    EXECUTABLE "D:/learning/Qt/yolo_widgets/build/Desktop_Qt_6_12_1_MSVC2022_64bit_Debug/yolo_widgets.exe"
    GENERATE_QT_CONF
)
