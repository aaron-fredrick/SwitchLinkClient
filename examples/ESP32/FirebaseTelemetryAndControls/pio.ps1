# Run this PlatformIO project regardless of the caller's working directory.
# Example: & "C:\path\to\pio.ps1" run -e esp32dev

Push-Location -LiteralPath $PSScriptRoot
try {
    & pio @args
    $exitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}

exit $exitCode
