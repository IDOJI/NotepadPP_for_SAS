param(
    [Parameter(Mandatory)][string]$SourceZip,
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'

function Update-EditorSource([string]$Path, [string]$Original, [string]$Replacement) {
    $code = [IO.File]::ReadAllText($Path)
    $newline = if ($code.Contains("`r`n")) { "`r`n" } else { "`n" }
    $Original = $Original -replace '\r?\n', $newline
    $Replacement = $Replacement -replace '\r?\n', $newline
    $index = $code.IndexOf($Original, [StringComparison]::Ordinal)
    if ($index -lt 0 -or $index -ne $code.LastIndexOf($Original, [StringComparison]::Ordinal)) {
        throw "Expected exactly one source match in ${Path}: $Original"
    }
    [IO.File]::WriteAllText($Path, $code.Replace($Original, $Replacement), [Text.UTF8Encoding]::new($false))
}

# Build Notepad++ Release x64 with the bundled SAS lexer, save behavior and themes.
$msbuild = (Get-Command msbuild.exe -ErrorAction SilentlyContinue).Source
if (!$msbuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $msbuild = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\Current\Bin\MSBuild.exe' | Select-Object -First 1
    }
}
if (!$msbuild) { throw 'Install the Visual Studio Desktop development with C++ workload to build the portable editor.' }
[IO.Compression.ZipFile]::ExtractToDirectory((Resolve-Path -LiteralPath $SourceZip).Path, $BuildDirectory)
$upstream = Join-Path $BuildDirectory 'notepad-plus-plus-8.9.8'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'LexSAS.cxx') -Destination (Join-Path $upstream 'lexilla/lexers/LexSAS.cxx') -Force
$editorSource = Join-Path $upstream 'PowerEditor/src'
$saveGuard = 'if (buf->isReadOnly()) //cannot save if readonly in Notepad++ or in Windows'
# Keep the in-app editing lock set throughout saving.
$protectedFileGuard = 'if (buf->getFileReadOnly() || buf->isMonitoringOn() || buf->isInaccessible() ||' +
    "`n`t`t`tNppParameters::getInstance().getNppGUI()._isFullReadOnlySavingForbidden)"
Update-EditorSource (Join-Path $editorSource 'NppIO.cpp') $saveGuard $protectedFileGuard

# Let Save & Close store a palette in the target mode before Notepad++ refreshes the frame.
Update-EditorSource (Join-Path $editorSource 'NppDarkMode.h') 'void setThemeName(const std::wstring& newThemeName);' 'void setThemeName(const std::wstring& newThemeName, bool useDark = isEnabled());'
Update-EditorSource (Join-Path $editorSource 'NppDarkMode.cpp') @'
void setThemeName(const std::wstring& newThemeName)
	{
		if (NppDarkMode::isEnabled())
'@ @'
void setThemeName(const std::wstring& newThemeName, bool useDark)
	{
		if (useDark)
'@

$palettes = Get-Content -LiteralPath (Join-Path $PSScriptRoot '../themes/SASThemes.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$themeCases = foreach ($palette in $palettes) {
    $dark = if ($palette.dark) { 'true' } else { 'false' }
    "`tif (lstrcmpi(fileName, L`"$($palette.name).xml`") == 0) return $dark;"
}
$styleSource = Join-Path $editorSource 'WinControls/ColourPicker/WordStyleDlg.cpp'
$styleAnchor = 'void WordStyleDlg::updateGlobalOverrideCtrls()'
$modeHelper = @"
static std::optional<bool> sasThemeUsesDarkMode(const wchar_t* fileName)
{
$($themeCases -join "`n")
	return std::nullopt;
}

$styleAnchor
"@
Update-EditorSource $styleSource '#include <memory>' "#include <memory>`n#include <optional>"
Update-EditorSource $styleSource $styleAnchor $modeHelper
Update-EditorSource $styleSource @'
const wchar_t* fn = ::PathFindFileName(_themeName.c_str());
						NppDarkMode::setThemeName((!NppDarkMode::isEnabled() && lstrcmp(fn, L"stylers.xml") == 0) ? L"" : fn);
'@ @'
auto& gui = NppParameters::getInstance().getNppGUI();
						const wchar_t* fn = ::PathFindFileName(gui._themeName.c_str());
						if (const auto dark = sasThemeUsesDarkMode(fn))
						{
							NppDarkMode::setThemeName(fn, *dark);
							if (*dark != NppDarkMode::isEnabled())
							{
								NppDarkMode::setWindowsMode(false);
								gui._darkmode._isEnabled = *dark;
								NppDarkMode::refreshDarkMode(_hParent);
							}
						}
						else
						{
							NppDarkMode::setThemeName((!NppDarkMode::isEnabled() && lstrcmp(fn, L"stylers.xml") == 0) ? L"" : fn);
						}
'@
# A mode refresh can ask the dialog to select the palette it just saved.
Update-EditorSource $styleSource @'
LRESULT iTheme = ::SendMessage(_hSwitch2ThemeCombo, CB_FINDSTRING, 1, reinterpret_cast<LPARAM>(themeName));
	if (iTheme == CB_ERR)
		return false;
'@ @'
LRESULT iTheme = ::SendMessage(_hSwitch2ThemeCombo, CB_FINDSTRING, 1, reinterpret_cast<LPARAM>(themeName));
	if (iTheme == CB_ERR)
		return false;
	if (!_isDirty && iTheme == _currentThemeIndex)
		return true;
'@
# Allow users with an existing mismatched profile to save their current palette again.
Update-EditorSource $styleSource @'
if (!::IsWindowVisible(_hSelf))
	{
		prepare2Cancel();
	}
	display();
'@ @'
if (!::IsWindowVisible(_hSelf))
	{
		prepare2Cancel();
		const auto& gui = NppParameters::getInstance().getNppGUI();
		const auto dark = sasThemeUsesDarkMode(::PathFindFileName(gui._themeName.c_str()));
		if (dark && *dark != NppDarkMode::isEnabled())
			::EnableWindow(::GetDlgItem(_hSelf, IDC_SAVECLOSE_BUTTON), TRUE);
	}
	display();
'@

$preferenceSource = Join-Path $editorSource 'WinControls/Preference/preferenceDlg.cpp'
Update-EditorSource $preferenceSource @'
NppDarkMode::autoThemeChildControls(_hSelf);

			if (_toolbarSubDlg._accentTip != nullptr)
'@ @'
NppDarkMode::autoThemeChildControls(_hSelf);
			if (_darkModeSubDlg.isCreated())
				::SendMessage(_darkModeSubDlg.getHSelf(), NPPM_INTERNAL_REFRESHDARKMODE, 0, 0);

			if (_toolbarSubDlg._accentTip != nullptr)
'@
Update-EditorSource $preferenceSource @'
::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_BLACK), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_RED), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_GREEN), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_BLUE), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_PURPLE), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_CYAN), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_OLIVE), nppGUI._darkmode._isEnabled);
			::EnableWindow(::GetDlgItem(_hSelf, IDC_RADIO_DARKMODE_CUSTOMIZED), nppGUI._darkmode._isEnabled);

			enableCustomizedColorCtrls(nppGUI._darkmode._isEnabled && id == IDC_RADIO_DARKMODE_CUSTOMIZED);

			return TRUE;
		}
'@ @'
[[fallthrough]];
		}

		case NPPM_INTERNAL_REFRESHDARKMODE:
		{
			const bool dark = NppDarkMode::isEnabled();
			const int mode = NppDarkMode::isWindowsModeEnabled() && NppDarkMode::isWindows10()
				? IDC_RADIO_DARKMODE_FOLLOWWINDOWS
				: (dark ? IDC_RADIO_DARKMODE_DARKMODE : IDC_RADIO_DARKMODE_LIGHTMODE);
			::CheckRadioButton(_hSelf, IDC_RADIO_DARKMODE_LIGHTMODE, IDC_RADIO_DARKMODE_FOLLOWWINDOWS, mode);
			const int tones[] = { IDC_RADIO_DARKMODE_BLACK, IDC_RADIO_DARKMODE_RED, IDC_RADIO_DARKMODE_GREEN,
				IDC_RADIO_DARKMODE_BLUE, IDC_RADIO_DARKMODE_PURPLE, IDC_RADIO_DARKMODE_CYAN,
				IDC_RADIO_DARKMODE_OLIVE, IDC_RADIO_DARKMODE_CUSTOMIZED };
			for (const int tone : tones)
				::EnableWindow(::GetDlgItem(_hSelf, tone), dark);
			enableCustomizedColorCtrls(dark && nppGUI._darkmode._colorTone == NppDarkMode::customizedTone);
			return TRUE;
		}
'@

Push-Location -LiteralPath (Join-Path $upstream 'PowerEditor/visual.net')
try {
    & $msbuild notepadPlus.sln /m /nologo /verbosity:minimal /p:Configuration=Release /p:Platform=x64 '/flp:logfile=build-errors.log;errorsonly'
    if ($LASTEXITCODE -ne 0) {
        $errors = Get-Content build-errors.log -TotalCount 3 -ErrorAction SilentlyContinue
        throw "Notepad++ build failed. $($errors -join ' ')"
    }
} finally {
    Pop-Location
}
Copy-Item -LiteralPath (Join-Path $upstream 'PowerEditor/bin64/notepad++.exe') -Destination $Destination -Force
