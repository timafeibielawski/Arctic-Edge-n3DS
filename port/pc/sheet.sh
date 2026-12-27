powershell -ExecutionPolicy Bypass -File sheet.ps1 "$(cygpath -w $(pwd)/$1)" "$(cygpath -w $(pwd)/$2)" ${3:-6} ${4:-1}
