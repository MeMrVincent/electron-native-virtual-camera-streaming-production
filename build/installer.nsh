; NSIS Custom Install/Uninstall Script
; 1. Prompts the user to register the virtual camera driver at the end of the installation phase.
; 2. Automatically unregisters the driver during uninstallation to avoid system registry clutter.

!macro customInstall
  ; Show MessageBox prompt to the user
  MessageBox MB_YESNO|MB_ICONQUESTION "${PRODUCT_NAME} Installer:$\r$\n$\r$\nDo you want to install and register the Virtual Camera driver into the system?$\r$\n(Click 'Yes' to register it for Taobao Live, Douyin Companion, OBS, etc.; Click 'No' to skip.)" IDNO skip_register
  
  DetailPrint "Registering ${PRODUCT_NAME} Driver..."
  ExecWait '"$SYSDIR\regsvr32.exe" /s "$INSTDIR\resources\native\virtual-camera\build\Release\VincentVirtualCameraRuntime.dll"'
  ExecWait '"$SYSDIR\regsvr32.exe" /s "$INSTDIR\resources\native\virtual-camera\build-x86\Release\VincentVirtualCameraRuntime.dll"'
  Goto done_register

skip_register:
  DetailPrint "User skipped ${PRODUCT_NAME} Driver registration."

done_register:
!macroend

!macro customUninstall
  ; Unregister driver DLLs cleanly during uninstallation
  DetailPrint "Unregistering ${PRODUCT_NAME} Driver..."
  ExecWait '"$SYSDIR\regsvr32.exe" /s /u "$INSTDIR\resources\native\virtual-camera\build\Release\VincentVirtualCameraRuntime.dll"'
  ExecWait '"$SYSDIR\regsvr32.exe" /s /u "$INSTDIR\resources\native\virtual-camera\build-x86\Release\VincentVirtualCameraRuntime.dll"'
!macroend
