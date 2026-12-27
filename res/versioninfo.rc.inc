/* Included by app.rc / installer.rc. Define RC_DESC and RC_FILENAME before including. */
VS_VERSION_INFO VERSIONINFO
 FILEVERSION    APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH, 0
 PRODUCTVERSION APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH, 0
 FILEOS 0x40004L
 FILETYPE 0x1L
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904B0"
    BEGIN
      VALUE "CompanyName",      APP_PUBLISHER_STR
      VALUE "FileDescription",  RC_DESC
      VALUE "FileVersion",      APP_VERSION_STR
      VALUE "InternalName",     RC_FILENAME
      VALUE "LegalCopyright",   "MIT License"
      VALUE "OriginalFilename", RC_FILENAME
      VALUE "ProductName",      APP_NAME_STR
      VALUE "ProductVersion",   APP_VERSION_STR
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0409, 1200
  END
END
