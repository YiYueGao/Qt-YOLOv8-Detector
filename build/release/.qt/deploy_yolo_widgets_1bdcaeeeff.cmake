include("D:/learning/Qt/yolo_widgets/build/release/.qt/QtDeploySupport.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/yolo_widgets-plugins.cmake" OPTIONAL)
set(__QT_DEPLOY_I18N_CATALOGS "qtbase")

qt6_deploy_runtime_dependencies(
    EXECUTABLE "D:/learning/Qt/yolo_widgets/build/release/yolo_widgets.exe"
    GENERATE_QT_CONF
)
