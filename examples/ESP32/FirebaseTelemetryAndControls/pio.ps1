# Run this PlatformIO project regardless of the caller's working directory.
# Example: & "C:\path\to\pio.ps1" run -e esp32dev

& pio -d $PSScriptRoot @args
exit $LASTEXITCODE
