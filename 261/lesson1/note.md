To make `pio` work permanently in every PowerShell and VS Code terminal from now on, follow these exact steps in order:

1. **Allow your PowerShell profile to load (Required once on Windows)**  
   Copy, paste, and press **Enter**:
   ```powershell
   Set-ExecutionPolicy -Scope CurrentUser -ExecutionPolicy RemoteSigned -Force
   ```
   *Verification:* The prompt returns cleanly with no red error text.

2. **Create your permanent PowerShell profile file (if it doesn't exist yet)**  
   Paste and press **Enter**:
   ```powershell
   if (!(Test-Path $PROFILE)) { New-Item -ItemType File -Path $PROFILE -Force | Out-Null }
   ```
   *Verification:* The prompt returns cleanly with no errors.

3. **Save the `pio` shortcut permanently into that profile**  
   Paste and press **Enter**:
   ```powershell
   Add-Content -Path $PROFILE -Value "`nfunction pio { python -m platformio `$args }"
   ```
   *Verification:* Run `Get-Content $PROFILE` and confirm you see the line `function pio { python -m platformio $args }` at the bottom.

4. **Load the profile in your current terminal**  
   Paste and press **Enter**:
   ```powershell
   . $PROFILE
   ```
   *Verification:* The prompt returns cleanly with no red error text.

5. **Confirm `pio` works now and permanently**  
   Run:
   ```powershell
   pio --version
   ```
   *Verification:* It prints **`PlatformIO Core, version 6.2.0`**. You can now close and reopen VS Code anytime and `pio run -e m5sticks3` will work immediately without typing `python -m platformio`.