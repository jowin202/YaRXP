QT       += core gui multimedia network

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG(debug, debug|release) {
    DESTDIR = build/debug
} else {
    DESTDIR = build/release
}

CONFIG += c++17 # Qt 6 requires C++17

# application icon (generated from icons/yarxp.svg)
win32: RC_ICONS = icons/yarxp.ico   # embedded into the .exe (explorer, taskbar)
macx: ICON = icons/yarxp.icns       # copied into the .app bundle (Finder, Dock)

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

#QMAKE_LFLAGS += -fuse-ld=lld --ld-path=/opt/homebrew/bin/ld64.lld

SOURCES += \
    PBS/mapconnection/connectedmapview.cpp \
    PBS/mapconnection/mapconnectiondialog.cpp \
    PBS/mapconnection/mapgraphicsitem.cpp \
    PBS/mapencounter/encounterslot.cpp \
    PBS/mapencounter/encounterwidget.cpp \
    PBS/mapencounter/mapencounterdialog.cpp \
    PBS/godot/godotexportdialog.cpp \
    PBS/godot/godotexporter.cpp \
    PBS/godot/pbsparser.cpp \
    PBS/web/webexportdialog.cpp \
    PBS/web/webexporter.cpp \
    PBS/web/webplan.cpp \
    PBS/web/webserver.cpp \
    PBS/editor/pbsdocument.cpp \
    PBS/editor/pbsfileeditor.cpp \
    PBS/editor/pbsimages.cpp \
    PBS/editor/pbsschema.cpp \
    PBS/editor/pbswidgets.cpp \
    PBS/editor/settingseditor.cpp \
    PBS/essentialsmapfiles.cpp \
    PBS/pbseditor.cpp \
    PBS/pbsfactory.cpp \
    PBS/trainers/trainereditor.cpp \
    PBS/trainers/trainerpokemon.cpp \
    PBS/trainers/trainertype.cpp \
    RXIO2/autotileset.cpp \
    RXIO2/factory.cpp \
    RXIO2/fileopener.cpp \
    RXIO2/iorgssad.cpp \
    RXIO2/parser.cpp \
    RXIO2/rpgdb.cpp \
    RXIO2/rpgeditorcontroller.cpp \
    RXIO2/rpgeventlistcontroller.cpp \
    RXIO2/rpgmapcontroller.cpp \
    RXIO2/rpgmapinfocontroller.cpp \
    RXIO2/rxexception.cpp \
    RXIO2/mapmove.cpp \
    RXIO2/tilesetmapping.cpp \
    RXIO2/searchthread.cpp \
    RXIO2/writer.cpp \
    dialogs/audiodialog.cpp \
    dialogs/combodialog.cpp \
    dialogs/imagechooserdialog.cpp \
    dialogs/imagedialog.cpp \
    dialogs/imagedisplaywidget.cpp \
    dialogs/jsondialog.cpp \
    dialogs/mapsizedialog.cpp \
    dialogs/listdialog.cpp \
    dialogs/maplocationarea.cpp \
    dialogs/maplocationfinderdialog.cpp \
    dialogs/mappropertiesdialog.cpp \
    dialogs/searcheventdialog.cpp \
    dialogs/switchvariablewidget.cpp \
    editors/abcbox.cpp \
    editors/abclist.cpp \
    editors/actors/editactors.cpp \
    editors/actors/editexpcurve.cpp \
    editors/actors/editoractorparameterlabel.cpp \
    editors/actors/editoractorparameterpage.cpp \
    editors/actors/editoractorparameters.cpp \
    editors/actors/generatecurvedialog.cpp \
    editors/animations/animationgraphicpreview.cpp \
    editors/animations/animationlabel.cpp \
    editors/animations/cellbatchdialog.cpp \
    editors/animations/cellpropertiesdialog.cpp \
    editors/animations/copyframesdialog.cpp \
    editors/animations/editanimations.cpp \
    editors/animations/entireslidedialog.cpp \
    editors/animations/flashsedialog.cpp \
    editors/animations/timingtable.cpp \
    editors/animations/tweeningdialog.cpp \
    editors/armors/editarmors.cpp \
    editors/checkboxlist.cpp \
    editors/classes/editclasses.cpp \
    editors/classes/skilllearning.cpp \
    editors/classes/tableskilllearning.cpp \
    editors/commonevents/editcommonevents.cpp \
    editors/dataeditor.cpp \
    editors/enemies/editenemies.cpp \
    editors/enemies/enemyactiondialog.cpp \
    editors/enemies/enemyactiontable.cpp \
    editors/items/edititems.cpp \
    editors/plusminusbox.cpp \
    editors/plusminuslist.cpp \
    editors/scripts/editscripts.cpp \
    editors/scripts/highlighter.cpp \
    editors/skills/editskills.cpp \
    editors/states/editstates.cpp \
    editors/system/editsystem.cpp \
    editors/tilesets/edittilesets.cpp \
    editors/tilesets/tile.cpp \
    editors/tilesets/tileseteditwidget.cpp \
    editors/tilesets/tilesetimagedialog.cpp \
    editors/tilesets/tilesetimagedocument.cpp \
    editors/tilesets/tilesetimageview.cpp \
    editors/tilesets/tilesetsavedialog.cpp \
    editors/troops/edittroops.cpp \
    editors/troops/troopeventpage.cpp \
    editors/troops/trooppageconditiondialog.cpp \
    editors/troops/trooppiclabel.cpp \
    editors/weapons/editweapons.cpp \
    events/commands/battleprocessingdialog.cpp \
    events/commands/buttoninputprocessingdialog.cpp \
    events/commands/changeactorgraphicdialog.cpp \
    events/commands/changeactornamedialog.cpp \
    events/commands/changeequipmentdialog.cpp \
    events/commands/changemapsettingsdialog.cpp \
    events/commands/changepartymemberdialog.cpp \
    events/commands/choicesdialog.cpp \
    events/commands/changecolortonedialog.cpp \
    events/commands/changestatedialog.cpp \
    events/commands/changetextoptionsdialog.cpp \
    events/commands/combocombodialog.cpp \
    events/commands/controlswitchesdialog.cpp \
    events/commands/controlvariablesdialog.cpp \
    events/commands/dealdamagedialog.cpp \
    events/commands/forceactiondialog.cpp \
    events/commands/increasedecreasedialog.cpp \
    events/commands/inputnumberdialog.cpp \
    events/commands/nameinputprocessingdialog.cpp \
    events/commands/picturedialog.cpp \
    events/commands/radiodialog.cpp \
    events/commands/screenshakedialog.cpp \
    events/commands/scrollmapdialog.cpp \
    events/commands/selfswitchdialog.cpp \
    events/commands/seteventlocationdialog.cpp \
    events/commands/shopgoodsdialog.cpp \
    events/commands/shopprocessingdialog.cpp \
    events/commands/showbattleanimationdialog.cpp \
    events/commands/showtextdialog.cpp \
    events/commands/singlecombodialog.cpp \
    events/commands/spinspindialog.cpp \
    events/commands/timerdialog.cpp \
    events/commands/transferplayerdialog.cpp \
    events/commands/weatherdialog.cpp \
    events/commands/conditionalbranchdialog.cpp \
    events/eventcommanddialog.cpp \
    events/eventdialog.cpp \
    events/eventlistitem.cpp \
    events/eventpage.cpp \
    events/eventdslserializer.cpp \
    events/eventstructure.cpp \
    events/eventscriptserializer.cpp \
    events/commands/moveroutedialog.cpp \
    export/aiexporter.cpp \
    import/eventreferencecheck.cpp \
    import/importdialog.cpp \
    import/importfilesdialog.cpp \
    import/importscreenshotdialog.cpp \
    import/screenshotmatcher.cpp \
    import/tilepickerdialog.cpp \
    import/tilesetcompare.cpp \
    main.cpp \
    mainwindow.cpp \
    viewer/maprectangle.cpp \
    viewer/mapselectrectangle.cpp \
    viewer/maptile.cpp \
    maptreewidget.cpp \
    viewer/mapview.cpp \
    viewer/tilesetrectangle.cpp \
    viewer/tilesetview.cpp \
    viewer/tilejumpbar.cpp \
    viewer/undodb.cpp

HEADERS += \
    PBS/mapconnection/connectedmapview.h \
    PBS/mapconnection/link.h \
    PBS/mapconnection/mapconnectiondialog.h \
    PBS/mapconnection/mapgraphicsitem.h \
    PBS/mapencounter/encounterslot.h \
    PBS/mapencounter/encounterwidget.h \
    PBS/mapencounter/mapencounterdialog.h \
    PBS/godot/godotexportdialog.h \
    PBS/godot/godotexporter.h \
    PBS/godot/pbsparser.h \
    PBS/web/webexportdialog.h \
    PBS/web/webexporter.h \
    PBS/web/webplan.h \
    PBS/web/webserver.h \
    PBS/editor/pbsdocument.h \
    PBS/editor/pbsfileeditor.h \
    PBS/editor/pbsimages.h \
    PBS/editor/pbsschema.h \
    PBS/editor/pbswidgets.h \
    PBS/editor/settingseditor.h \
    PBS/essentialsmapfiles.h \
    PBS/pbseditor.h \
    PBS/pbsfactory.h \
    PBS/trainers/trainereditor.h \
    PBS/trainers/trainerpokemon.h \
    PBS/trainers/trainertype.h \
    RXIO2/autotileset.h \
    RXIO2/factory.h \
    RXIO2/fileopener.h \
    RXIO2/iorgssad.h \
    RXIO2/parser.h \
    RXIO2/rpgdb.h \
    RXIO2/rpgeditorcontroller.h \
    RXIO2/rpgeventlistcontroller.h \
    RXIO2/rpgmapcontroller.h \
    RXIO2/rpgmapinfocontroller.h \
    RXIO2/rxexception.h \
    RXIO2/searchthread.h \
    RXIO2/writer.h \
    RXIO2/mapmove.h \
    RXIO2/tilesetmapping.h \
    dialogs/audiodialog.h \
    dialogs/combodialog.h \
    dialogs/imagechooserdialog.h \
    dialogs/imagedialog.h \
    dialogs/imagedisplaywidget.h \
    dialogs/jsondialog.h \
    dialogs/mapsizedialog.h \
    dialogs/listdialog.h \
    dialogs/maplocationarea.h \
    dialogs/maplocationfinderdialog.h \
    dialogs/mappropertiesdialog.h \
    dialogs/searcheventdialog.h \
    dialogs/switchvariablewidget.h \
    editors/abcbox.h \
    editors/abclist.h \
    editors/actors/editactors.h \
    editors/actors/editexpcurve.h \
    editors/actors/editoractorparameterlabel.h \
    editors/actors/editoractorparameterpage.h \
    editors/actors/editoractorparameters.h \
    editors/actors/generatecurvedialog.h \
    editors/animations/animationgraphicpreview.h \
    editors/animations/animationlabel.h \
    editors/animations/cellbatchdialog.h \
    editors/animations/cellpropertiesdialog.h \
    editors/animations/copyframesdialog.h \
    editors/animations/editanimations.h \
    editors/animations/entireslidedialog.h \
    editors/animations/flashsedialog.h \
    editors/animations/timingtable.h \
    editors/animations/tweeningdialog.h \
    editors/armors/editarmors.h \
    editors/checkboxlist.h \
    editors/classes/editclasses.h \
    editors/classes/skilllearning.h \
    editors/classes/tableskilllearning.h \
    editors/commonevents/editcommonevents.h \
    editors/dataeditor.h \
    editors/enemies/editenemies.h \
    editors/enemies/enemyactiondialog.h \
    editors/enemies/enemyactiontable.h \
    editors/items/edititems.h \
    editors/plusminusbox.h \
    editors/plusminuslist.h \
    editors/scripts/editscripts.h \
    editors/scripts/highlighter.h \
    editors/skills/editskills.h \
    editors/states/editstates.h \
    editors/system/editsystem.h \
    editors/tilesets/edittilesets.h \
    editors/tilesets/tile.h \
    editors/tilesets/tileseteditwidget.h \
    editors/tilesets/tilesetimagedialog.h \
    editors/tilesets/tilesetimagedocument.h \
    editors/tilesets/tilesetimageview.h \
    editors/tilesets/tilesetsavedialog.h \
    editors/troops/edittroops.h \
    editors/troops/troopeventpage.h \
    editors/troops/trooppageconditiondialog.h \
    editors/troops/trooppiclabel.h \
    editors/weapons/editweapons.h \
    events/commands/battleprocessingdialog.h \
    events/commands/buttoninputprocessingdialog.h \
    events/commands/changeactorgraphicdialog.h \
    events/commands/changeactornamedialog.h \
    events/commands/changeequipmentdialog.h \
    events/commands/changemapsettingsdialog.h \
    events/commands/changepartymemberdialog.h \
    events/commands/choicesdialog.h \
    events/commands/changecolortonedialog.h \
    events/commands/changestatedialog.h \
    events/commands/changetextoptionsdialog.h \
    events/commands/combocombodialog.h \
    events/commands/controlswitchesdialog.h \
    events/commands/controlvariablesdialog.h \
    events/commands/dealdamagedialog.h \
    events/commands/forceactiondialog.h \
    events/commands/increasedecreasedialog.h \
    events/commands/inputnumberdialog.h \
    events/commands/nameinputprocessingdialog.h \
    events/commands/picturedialog.h \
    events/commands/radiodialog.h \
    events/commands/screenshakedialog.h \
    events/commands/scrollmapdialog.h \
    events/commands/selfswitchdialog.h \
    events/commands/seteventlocationdialog.h \
    events/commands/shopgoodsdialog.h \
    events/commands/shopprocessingdialog.h \
    events/commands/showbattleanimationdialog.h \
    events/commands/showtextdialog.h \
    events/commands/singlecombodialog.h \
    events/commands/spinspindialog.h \
    events/commands/timerdialog.h \
    events/commands/transferplayerdialog.h \
    events/commands/weatherdialog.h \
    events/commands/conditionalbranchdialog.h \
    events/eventcommanddialog.h \
    events/eventdialog.h \
    events/eventlistitem.h \
    events/eventpage.h \
    events/eventdslserializer.h \
    events/eventstructure.h \
    events/eventscriptserializer.h \
    events/commands/moveroutedialog.h \
    export/aiexporter.h \
    import/eventreferencecheck.h \
    import/importdialog.h \
    import/importfilesdialog.h \
    import/importscreenshotdialog.h \
    import/screenshotmatcher.h \
    import/tilepickerdialog.h \
    import/tilesetcompare.h \
    mainwindow.h \
    viewer/maprectangle.h \
    viewer/mapselectrectangle.h \
    viewer/maptile.h \
    maptreewidget.h \
    viewer/mapview.h \
    viewer/tilesetrectangle.h \
    viewer/tilesetview.h \
    viewer/tilejumpbar.h \
    viewer/undodb.h

FORMS += \
    PBS/mapconnection/mapconnectiondialog.ui \
    PBS/mapencounter/encounterslot.ui \
    PBS/mapencounter/encounterwidget.ui \
    PBS/mapencounter/mapencounterdialog.ui \
    PBS/godot/godotexportdialog.ui \
    PBS/web/webexportdialog.ui \
    PBS/pbseditor.ui \
    PBS/trainers/trainereditor.ui \
    PBS/trainers/trainerpokemon.ui \
    PBS/trainers/trainertype.ui \
    dialogs/audiodialog.ui \
    dialogs/combodialog.ui \
    dialogs/imagechooserdialog.ui \
    dialogs/imagedialog.ui \
    dialogs/jsondialog.ui \
    dialogs/mapsizedialog.ui \
    dialogs/listdialog.ui \
    dialogs/maplocationfinderdialog.ui \
    dialogs/mappropertiesdialog.ui \
    dialogs/searcheventdialog.ui \
    dialogs/switchvariablewidget.ui \
    editors/abcbox.ui \
    editors/abclist.ui \
    editors/actors/editactors.ui \
    editors/actors/editexpcurve.ui \
    editors/actors/editoractorparameterpage.ui \
    editors/actors/editoractorparameters.ui \
    editors/actors/generatecurvedialog.ui \
    editors/animations/cellbatchdialog.ui \
    editors/animations/cellpropertiesdialog.ui \
    editors/animations/copyframesdialog.ui \
    editors/animations/editanimations.ui \
    editors/animations/entireslidedialog.ui \
    editors/animations/flashsedialog.ui \
    editors/animations/tweeningdialog.ui \
    editors/armors/editarmors.ui \
    editors/checkboxlist.ui \
    editors/classes/editclasses.ui \
    editors/classes/skilllearning.ui \
    editors/commonevents/editcommonevents.ui \
    editors/dataeditor.ui \
    editors/enemies/editenemies.ui \
    editors/enemies/enemyactiondialog.ui \
    editors/items/edititems.ui \
    editors/plusminusbox.ui \
    editors/plusminuslist.ui \
    editors/scripts/editscripts.ui \
    editors/skills/editskills.ui \
    editors/states/editstates.ui \
    editors/system/editsystem.ui \
    editors/tilesets/edittilesets.ui \
    editors/tilesets/tilesetimagedialog.ui \
    editors/tilesets/tilesetsavedialog.ui \
    editors/troops/edittroops.ui \
    editors/troops/troopeventpage.ui \
    editors/troops/trooppageconditiondialog.ui \
    editors/weapons/editweapons.ui \
    events/commands/battleprocessingdialog.ui \
    events/commands/buttoninputprocessingdialog.ui \
    events/commands/changeactorgraphicdialog.ui \
    events/commands/changeactornamedialog.ui \
    events/commands/changeequipmentdialog.ui \
    events/commands/changemapsettingsdialog.ui \
    events/commands/changepartymemberdialog.ui \
    events/commands/choicesdialog.ui \
    events/commands/changecolortonedialog.ui \
    events/commands/changestatedialog.ui \
    events/commands/changetextoptionsdialog.ui \
    events/commands/combocombodialog.ui \
    events/commands/controlswitchesdialog.ui \
    events/commands/controlvariablesdialog.ui \
    events/commands/dealdamagedialog.ui \
    events/commands/forceactiondialog.ui \
    events/commands/increasedecreasedialog.ui \
    events/commands/inputnumberdialog.ui \
    events/commands/nameinputprocessingdialog.ui \
    events/commands/picturedialog.ui \
    events/commands/radiodialog.ui \
    events/commands/screenshakedialog.ui \
    events/commands/scrollmapdialog.ui \
    events/commands/selfswitchdialog.ui \
    events/commands/seteventlocationdialog.ui \
    events/commands/shopgoodsdialog.ui \
    events/commands/shopprocessingdialog.ui \
    events/commands/showbattleanimationdialog.ui \
    events/commands/showtextdialog.ui \
    events/commands/singlecombodialog.ui \
    events/commands/spinspindialog.ui \
    events/commands/timerdialog.ui \
    events/commands/transferplayerdialog.ui \
    events/commands/weatherdialog.ui \
    events/commands/conditionalbranchdialog.ui \
    events/eventcommanddialog.ui \
    events/eventdialog.ui \
    events/eventpage.ui \
    events/commands/moveroutedialog.ui \
    import/importdialog.ui \
    import/importfilesdialog.ui \
    import/importscreenshotdialog.ui \
    import/tilepickerdialog.ui \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

RESOURCES += \
    PBS/godot/godot.qrc \
    PBS/web/engine.qrc \
    icons.qrc

SUBDIRS += \
    RXIO/RXIO.pro
