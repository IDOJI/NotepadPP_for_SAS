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
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '../src/sas_heading.h') -Destination (Join-Path $upstream 'lexilla/lexers/sas_heading.h') -Force
$lexerHeader = Join-Path $upstream 'lexilla/include/SciLexer.h'
Update-EditorSource $lexerHeader '#define SCE_SAS_STATEMENT 15' @'
#define SCE_SAS_STATEMENT 15
#define SCE_SAS_MACRO_REFERENCE 16
#define SCE_SAS_SECTION_HEADING 17
#define SCE_SAS_SECTION_HEADING_2 18
#define SCE_SAS_SECTION_HEADING_3 19
#define SCE_SAS_SECTION_HEADING_4 20
#define SCE_SAS_SECTION_HEADING_5 21
#define SCE_SAS_SECTION_HEADING_6 22
#define SCE_SAS_PROJECT_INFORMATION 23
'@
$editorSource = Join-Path $upstream 'PowerEditor/src'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'SasDetachedTab.h') -Destination $editorSource -Force

# Open a dragged-out tab as a separate window without sharing writable settings.
$editorCore = Join-Path $editorSource 'Notepad_plus.cpp'
Update-EditorSource $editorCore '#include "ImageListSet.h"' @'
#include "ImageListSet.h"
#include "SasDetachedTab.h"
'@
Update-EditorSource $editorCore @'
void Notepad_plus::docOpenInNewInstance(FileTransferMode mode, int x, int y)
{
	BufferID bufferID = _pEditView->getCurrentBufferID();
	Buffer * buf = MainFileManager.getBufferByID(bufferID);
	if (buf->isUntitled() || buf->isDirty())
'@ @'
void Notepad_plus::docOpenInNewInstance(FileTransferMode mode, int x, int y)
{
	BufferID bufferID = _pEditView->getCurrentBufferID();
	Buffer * buf = MainFileManager.getBufferByID(bufferID);
	if (SasDetachedTab::isPortable())
	{
		const HWND window = _pPublicInterface->getHSelf();
		if (buf->isUntitled() || buf->isDirty())
		{
			if (NppDarkMode::darkMessageBoxW(window, L"Save this tab before opening it in a new window?",
				L"Open tab in a new window", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
			buf = MainFileManager.getBufferByID(bufferID);
			if (!buf || _pEditView->getCurrentBufferID() != bufferID) return;
			if (!(buf->isUntitled() ? fileSaveAs(bufferID) : fileSave(bufferID))) return;
			buf = MainFileManager.getBufferByID(bufferID);
			if (!buf || buf->isUntitled() || buf->isDirty() || _pEditView->getCurrentBufferID() != bufferID) return;
		}
		const auto& params = NppParameters::getInstance();
		const LangType language = buf->getLangType();
		if (!SasDetachedTab::launch(params.getNppPath(), params.getUserPath(), params.getUserPluginConfDir(),
			buf->getFullPathName(), language == L_USER ? nullptr : ScintillaEditView::_langNameInfoArray[language]._langName,
			static_cast<int>(_pEditView->getCurrentLineNumber() + 1),
			static_cast<int>(_pEditView->getCurrentColumnNumber() + 1), x, y, buf->isReadOnly()))
		{
			NppDarkMode::darkMessageBoxW(window, L"The new window could not open the tab. It is still open here.",
				L"Open tab in a new window", MB_OK | MB_ICONWARNING);
			return;
		}
		if (mode == TransferMove) doClose(bufferID, currentView());
		return;
	}
	if (buf->isUntitled() || buf->isDirty())
'@
$editorWindow = Join-Path $editorSource 'Notepad_plus_Window.cpp'
Update-EditorSource $editorWindow '#include "Notepad_plus_Window.h"' @'
#include "Notepad_plus_Window.h"
#include "SasDetachedTab.h"
'@
Update-EditorSource $editorWindow @'
	if (NULL == _hSelf)
		throw std::runtime_error("Notepad_plus_Window::init : CreateWindowEx() function return null");
'@ @'
	if (NULL == _hSelf)
		throw std::runtime_error("Notepad_plus_Window::init : CreateWindowEx() function return null");
	const bool detached = SasDetachedTab::isDetached(nppParams.getNppPath(), nppParams.getUserPath());
	if (detached)
		::SetPropW(_hSelf, SasDetachedTab::windowProperty, reinterpret_cast<HANDLE>(SasDetachedTab::starting));
'@
Update-EditorSource $editorWindow @'
	if (nppGUI._newDocDefaultSettings._addNewDocumentOnStartup && nppGUI._rememberLastSession)
'@ @'
	if (!detached && nppGUI._newDocDefaultSettings._addNewDocumentOnStartup && nppGUI._rememberLastSession)
'@
Update-EditorSource $editorWindow @'
	scnN.nmhdr.code = NPPN_READY;
	scnN.nmhdr.hwndFrom = _hSelf;
	scnN.nmhdr.idFrom = 0;
	_notepad_plus_plus_core._pluginsManager.notify(&scnN);
'@ @'
	scnN.nmhdr.code = NPPN_READY;
	scnN.nmhdr.hwndFrom = _hSelf;
	scnN.nmhdr.idFrom = 0;
	_notepad_plus_plus_core._pluginsManager.notify(&scnN);
	if (detached && !_notepad_plus_plus_core._pEditView->getCurrentBuffer()->isUntitled())
		::SetPropW(_hSelf, SasDetachedTab::windowProperty, reinterpret_cast<HANDLE>(SasDetachedTab::ready));
'@
$settingsSource = Join-Path $editorSource 'Parameters.cpp'
Update-EditorSource $settingsSource '#include "Parameters.h"' @'
#include "Parameters.h"
#include "SasDetachedTab.h"
'@
Update-EditorSource $settingsSource @'
			_sessionPath = _userPath; // reset session path
'@ @'
			_sessionPath = _userPath; // reset session path
			if (SasDetachedTab::isDetached(_nppPath, _userPath))
				_userPluginConfDir = _userPath + L"\\plugins\\Config";
'@
Update-EditorSource $settingsSource @'
					NppXml::Element p_cloneElement = NppXml::insertEndChild(mapUserLexers[modelLexerName], wordsStyleFromModel);

					// if using the default colors, need to override fgColor and bgColor
					if (useDefaultColors)
'@ @'
					NppXml::Element p_cloneElement = NppXml::insertEndChild(mapUserLexers[modelLexerName], wordsStyleFromModel);

					if (std::strcmp(modelLexerName, "sas") == 0 && modelWordsStyleID == std::to_string(SCE_SAS_PROJECT_INFORMATION))
					{
						// Keep the information fill distinct when adding it to a saved theme.
						const int bg = hexStrVal(defaultBgColor.c_str());
						const bool dark = bg >= 0 && 299 * ((bg >> 16) & 255) +
							587 * ((bg >> 8) & 255) + 114 * (bg & 255) < 128000;
						NppXml::setAttribute(p_cloneElement, "bgColor", dark ? "8DDCC9" : "C0EEE2");
					}
					else if (useDefaultColors)
'@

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

# Portable font preferences belong to the profile, not the palette XML.
$parametersHeader = Join-Path $editorSource 'Parameters.h'
$parametersSource = Join-Path $editorSource 'Parameters.cpp'
$viewSource = Join-Path $editorSource 'ScintillaComponent/ScintillaEditView.cpp'

# Give SAS one guide for each full indentation step, including the one next to the text.
$scintilla = Join-Path $upstream 'scintilla'
Update-EditorSource (Join-Path $scintilla 'include/Scintilla.iface') 'val SC_IV_LOOKBOTH=3' @'
val SC_IV_LOOKBOTH=3
val SC_IV_LOOKBOTHCOMPLETE=4
'@
Update-EditorSource (Join-Path $scintilla 'include/Scintilla.h') '#define SC_IV_LOOKBOTH 3' @'
#define SC_IV_LOOKBOTH 3
#define SC_IV_LOOKBOTHCOMPLETE 4
'@
Update-EditorSource (Join-Path $scintilla 'include/ScintillaTypes.h') @'
	LookForward = 2,
	LookBoth = 3,
'@ @'
	LookForward = 2,
	LookBoth = 3,
	LookBothComplete = 4,
'@
$editView = Join-Path $scintilla 'src/EditView.cxx'
Update-EditorSource (Join-Path $scintilla 'src/Document.h') @'
	[[nodiscard]] bool UseContainerLexing() const noexcept;
'@ @'
	[[nodiscard]] bool UseContainerLexing() const noexcept;
	[[nodiscard]] std::string_view LexerName() const {
		const char *name = instance ? instance->GetName() : nullptr;
		return name ? name : "";
	}
'@
Update-EditorSource $editView @'
void FillLineRemainder(Surface *surface, const EditModel &model, const ViewStyle &vsDraw, const LineLayout *ll,
'@ @'
static ColourOptional LineBackground(const EditModel &model, const ViewStyle &vsDraw, const LineLayout *ll, Sci::Line line) {
	const Style &style = vsDraw.styles[ll->LastStyle()];
	if (style.eolFilled) {
		const auto* lexer = model.pdoc->GetLexInterface();
		// Preserve the SAS heading color under the caret and in wrapped indentation.
		if (lexer && lexer->LexerName() == "sas")
			return vsDraw.Background(model.GetMark(line), model.caret.active, false).value_or(style.back);
	}
	return vsDraw.Background(model.GetMark(line), model.caret.active, ll->containsCaret);
}

void FillLineRemainder(Surface *surface, const EditModel &model, const ViewStyle &vsDraw, const LineLayout *ll,
'@
Update-EditorSource $editView @'
		const ColourOptional background = vsDraw.Background(model.GetMark(line), model.caret.active, ll->containsCaret);
		if (background) {
'@ @'
		const ColourOptional background = LineBackground(model, vsDraw, ll, line);
		if (background) {
'@
Update-EditorSource $editView @'
	// See if something overrides the line background colour.
	const ColourOptional background = vsDraw.Background(model.GetMark(line), model.caret.active, ll->containsCaret);
'@ @'
	// See if something overrides the line background colour.
	const ColourOptional background = LineBackground(model, vsDraw, ll, line);
'@
Update-EditorSource $editView @'
	if (AnyOf(vsDraw.viewIndentationGuides, IndentView::LookForward, IndentView::LookBoth)
'@ @'
	const bool complete = vsDraw.viewIndentationGuides == IndentView::LookBothComplete;
	if ((complete || AnyOf(vsDraw.viewIndentationGuides, IndentView::LookForward, IndentView::LookBoth))
'@
Update-EditorSource $editView @'
		for (int indentPos = model.pdoc->IndentSize(); indentPos < indentSpace; indentPos += model.pdoc->IndentSize()) {
			const XYPOSITION xIndent = std::floor(indentPos * vsDraw.spaceWidth);
			if (xIndent < xStartText) {
				DrawIndentGuide(surface, xIndent + xStart, rcLine,	ll->xHighlightGuide == xIndent, offsetGuide);
'@ @'
		const int lastIndent = complete ? indentSpace : indentSpace - 1;
		for (int indentPos = model.pdoc->IndentSize(); indentPos <= lastIndent; indentPos += model.pdoc->IndentSize()) {
			const XYPOSITION xIndent = std::floor(indentPos * vsDraw.spaceWidth);
			// DrawIndentGuide paints one pixel to the right of its origin.
			const XYPOSITION guideOrigin = xIndent - (complete ? 2 : 0);
			if (guideOrigin < xStartText) {
				DrawIndentGuide(surface, guideOrigin + xStart, rcLine,	ll->xHighlightGuide == xIndent, offsetGuide);
'@
Update-EditorSource $viewSource @'
		const int docIndentMode = isPythonStyleIndentation(typeDoc) ? SC_IV_LOOKFORWARD : SC_IV_LOOKBOTH;
'@ @'
		const int docIndentMode = typeDoc == L_SAS ? SC_IV_LOOKBOTHCOMPLETE :
			(isPythonStyleIndentation(typeDoc) ? SC_IV_LOOKFORWARD : SC_IV_LOOKBOTH);
'@
Update-EditorSource $viewSource @'
	const int docIndentMode = isPythonStyleIndentation(typeDoc) ? SC_IV_LOOKFORWARD : SC_IV_LOOKBOTH;
	execute(SCI_SETINDENTATIONGUIDES, willBeShown ? docIndentMode : SC_IV_NONE);
'@ @'
	const int docIndentMode = typeDoc == L_SAS ? SC_IV_LOOKBOTHCOMPLETE :
		(isPythonStyleIndentation(typeDoc) ? SC_IV_LOOKFORWARD : SC_IV_LOOKBOTH);
	execute(SCI_SETINDENTATIONGUIDES, willBeShown ? docIndentMode : SC_IV_NONE);
'@

Update-EditorSource $viewSource @'
	makeStyle(langType, pKwArray);

	if (whichList & LIST_0)
'@ @'
	makeStyle(langType, pKwArray);

	if (langType == L_SAS)
	{
		auto* sas = NppParameters::getInstance().getLStylerArray().getLexerStylerByName(L"sas");
		const auto bg = static_cast<COLORREF>(execute(SCI_STYLEGETBACK, SCE_SAS_IDENTIFIER));
		const bool dark = 299 * GetRValue(bg) + 587 * GetGValue(bg) + 114 * GetBValue(bg) < 128000;
		const auto* callStyle = sas ? sas->findByID(SCE_SAS_MACRO) : nullptr;
		// Older saved palettes used the generic MACRO style for calls.
		if (!callStyle || callStyle->_styleDesc != L"MACRO CALL")
		{
			execute(SCI_STYLESETFORE, SCE_SAS_MACRO, dark ? RGB(128, 174, 255) : RGB(25, 93, 181));
			execute(SCI_STYLESETFORE, SCE_SAS_MACRO_FUNCTION, dark ? RGB(249, 228, 139) : RGB(121, 91, 0));
		}
		const bool legacy = !sas || !sas->findByID(SCE_SAS_SECTION_HEADING_2);
		const auto* macro = sas ? sas->findByID(SCE_SAS_MACRO_KEYWORD) : nullptr;
		const auto applySyntaxColors = [&](int id, const Style* existing, COLORREF foreground, COLORREF background) {
			Style style = existing ? *existing : Style{};
			style._styleID = id;
			style._bgColor = background;
			style._fgColor = foreground;
			if (!existing) style._fontStyle = FONTSTYLE_NONE;
			setStyle(style);
		};
		// A portable upgrade keeps the user's saved themes. Refresh the old
		// shipped colors and supply missing styles without replacing custom colors.
		if (!macro || (legacy && (macro->_fgColor == RGB(216, 174, 255) || macro->_fgColor == RGB(113, 53, 162))))
		{
			const COLORREF foreground = !bg ? RGB(207, 52, 207) : dark ? RGB(228, 81, 228) : RGB(138, 20, 127);
			applySyntaxColors(SCE_SAS_MACRO_KEYWORD, macro, foreground, macro ? macro->_bgColor : bg);
		}
		if (!sas || !sas->findByID(SCE_SAS_MACRO_REFERENCE))
			applySyntaxColors(SCE_SAS_MACRO_REFERENCE, nullptr, dark ? RGB(101, 224, 209) : RGB(0, 91, 84), bg);
		constexpr COLORREF previousDarkHeadings[] = {RGB(29, 56, 94), RGB(36, 68, 108), RGB(45, 80, 122),
			RGB(54, 92, 136), RGB(64, 102, 150), RGB(72, 114, 161)};
		constexpr COLORREF previousLightHeadings[] = {RGB(154, 187, 235), RGB(171, 199, 238), RGB(183, 208, 241),
			RGB(195, 217, 245), RGB(206, 225, 247), RGB(217, 233, 251)};
		constexpr COLORREF darkHeadingText = RGB(255, 249, 237);
		constexpr COLORREF lightHeadingText = RGB(67, 43, 16);
		constexpr COLORREF darkHeadings[] = {RGB(67, 54, 119), RGB(118, 71, 24), RGB(126, 79, 29),
			RGB(134, 88, 35), RGB(141, 96, 40), RGB(148, 104, 45)};
		constexpr COLORREF lightHeadings[] = {RGB(182, 180, 236), RGB(237, 198, 129), RGB(240, 207, 144),
			RGB(243, 216, 159), RGB(245, 221, 174), RGB(247, 227, 187)};
		for (int id = SCE_SAS_SECTION_HEADING; id <= SCE_SAS_SECTION_HEADING_6; ++id)
		{
			execute(SCI_STYLESETEOLFILLED, id, true);
			const int level = id - SCE_SAS_SECTION_HEADING;
			const auto* style = sas ? sas->findByID(id) : nullptr;
			if (style)
			{
				const bool oldPink = legacy && style->_bgColor == bg &&
					(style->_fgColor == RGB(244, 166, 200) || style->_fgColor == RGB(138, 47, 91));
				const bool oldBlue = (style->_fgColor == RGB(243, 250, 255) && style->_bgColor == previousDarkHeadings[level]) ||
					(style->_fgColor == RGB(16, 45, 80) && style->_bgColor == previousLightHeadings[level]);
				const bool oldAmber = level == 0 &&
					((style->_fgColor == darkHeadingText && style->_bgColor == RGB(110, 63, 18)) ||
						(style->_fgColor == lightHeadingText && style->_bgColor == RGB(231, 189, 110)));
				if (!oldPink && !oldBlue && !oldAmber) continue;
			}
			applySyntaxColors(id, style, dark ? darkHeadingText : lightHeadingText,
				dark ? darkHeadings[level] : lightHeadings[level]);
		}
		if (!sas || !sas->findByID(SCE_SAS_PROJECT_INFORMATION))
			applySyntaxColors(SCE_SAS_PROJECT_INFORMATION, nullptr, RGB(18, 53, 41),
				dark ? RGB(141, 220, 201) : RGB(192, 238, 226));
		execute(SCI_STYLESETEOLFILLED, SCE_SAS_PROJECT_INFORMATION, true);
		// Keep italics on comments while honoring the palette and global override for bold.
		for (int style = SCE_SAS_DEFAULT; style <= SCE_SAS_PROJECT_INFORMATION; ++style)
		{
			const bool comment = style == SCE_SAS_COMMENT || style == SCE_SAS_COMMENTLINE ||
				style == SCE_SAS_COMMENTBLOCK || style >= SCE_SAS_SECTION_HEADING;
			execute(SCI_STYLESETITALIC, style, comment);
		}
	}

	if (whichList & LIST_0)
'@
Update-EditorSource $parametersHeader @'
	bool enableFont = false;
	bool enableFontSize = false;
'@ @'
	// Portable editor font is independent of the active palette.
	bool enableFont = true;
	bool enableFontSize = true;
	std::wstring sasFontName = L"D2Coding";
	int sasFontSize = 12;
'@
Update-EditorSource $parametersSource @'
	_nppPath = nppPath;

	//Initialize current directory to startup directory
'@ @'
	_nppPath = nppPath;

	// Register the bundled non-ligature faces only in this editor process.
	for (const wchar_t* font : {L"fonts\\D2Coding-Regular.ttf", L"fonts\\D2Coding-Bold.ttf"})
	{
		std::wstring fontPath(_nppPath);
		pathAppend(fontPath, font);
		::AddFontResourceExW(fontPath.c_str(), FR_PRIVATE, nullptr);
	}

	//Initialize current directory to startup directory
'@
Update-EditorSource $parametersSource @'
			_nppGUI._globalOverride.enableFont = getBoolAttribute(childNode, "font");
			_nppGUI._globalOverride.enableFontSize = getBoolAttribute(childNode, "fontSize");
'@ @'
			// Older profiles have no palette-independent font choice.
			auto& font = _nppGUI._globalOverride;
			if (const char* saved = NppXml::attribute(childNode, "sasFontName"))
			{
				font.sasFontName = string2wstring(saved);
				if (font.sasFontName.empty()) font.sasFontName = L"D2Coding";
				font.enableFont = getBoolAttribute(childNode, "font", true);
				font.enableFontSize = getBoolAttribute(childNode, "fontSize", true);
				font.sasFontSize = getRangeDefaultAttribute(childNode, "sasFontSize", 1, 99, 12);
			}
'@
Update-EditorSource $parametersSource @'
		setBoolAttribute(GUIConfigElement, "fontSize", _nppGUI._globalOverride.enableFontSize);
'@ @'
		setBoolAttribute(GUIConfigElement, "fontSize", _nppGUI._globalOverride.enableFontSize);
		NppXml::setAttribute(GUIConfigElement, "sasFontName", wstring2string(_nppGUI._globalOverride.sasFontName));
		NppXml::setAttribute(GUIConfigElement, "sasFontSize", _nppGUI._globalOverride.sasFontSize);
'@
Update-EditorSource $parametersSource @'
bool NppParameters::getUserStylersFromXmlTree()
{
'@ @'
// GDI includes process-private fonts; no registry or system font changes.
static int CALLBACK sasFontFound(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM context)
{
	*reinterpret_cast<bool*>(context) = true;
	return 0;
}

static bool sasFontAvailable(const std::wstring& family)
{
	if (family.empty() || family.size() >= LF_FACESIZE) return false;
	LOGFONTW query{};
	query.lfCharSet = DEFAULT_CHARSET;
	wcscpy_s(query.lfFaceName, family.c_str());
	HDC dc = ::GetDC(nullptr);
	if (!dc) return false;
	bool found = false;
	::EnumFontFamiliesExW(dc, &query, sasFontFound, reinterpret_cast<LPARAM>(&found), 0);
	::ReleaseDC(nullptr, dc);
	return found;
}

bool NppParameters::getUserStylersFromXmlTree()
{
'@
Update-EditorSource $parametersSource @'
	return feedStylerArray(root);	// transfer the XML data structure into Notepad++'s internal data structure
'@ @'
	if (!feedStylerArray(root)) return false;
	auto& font = _nppGUI._globalOverride;
	const std::wstring resolved = sasFontAvailable(font.sasFontName) ? font.sasFontName :
		(sasFontAvailable(L"D2Coding") ? L"D2Coding" : L"Consolas");
	if (Style* style = _widgetStyleArray.findByName(L"Global override"))
	{
		style->_isFontEnabled = true;
		style->_fontName = resolved;
		style->_fontSize = font.sasFontSize;
	}
	if (Style* style = _widgetStyleArray.findByName(L"Default Style"))
	{
		if (style->_fontName == L"D2Coding" && !sasFontAvailable(L"D2Coding"))
			style->_fontName = L"Consolas";
	}
	return true;
'@
Update-EditorSource $styleSource @'
							NppParameters& nppParamInst = NppParameters::getInstance();
							if (_restoreInvalid)
'@ @'
							NppParameters& nppParamInst = NppParameters::getInstance();
							// Reload the original palette with the saved font, not the preview.
							restoreGlobalOverrideValues();
							if (_restoreInvalid)
'@
Update-EditorSource $styleSource @'
					case IDC_BOLD_CHECK :
						updateFontStyleStatus(BOLD_STATUS);
						notifyDataModified();
'@ @'
					case IDC_BOLD_CHECK :
						updateFontStyleStatus(BOLD_STATUS);
						if (_currentLexerIndex == 0 && getCurrentStyler()._styleDesc == L"Global override" &&
							::SendMessage(_hCheckBold, BM_GETCHECK, 0, 0) == BST_CHECKED)
						{
							NppParameters::getInstance().getGlobalOverrideStyle().enableBold = true;
							::SendDlgItemMessage(_hSelf, IDC_GLOBAL_BOLD_CHECK, BM_SETCHECK, BST_CHECKED, 0);
						}
						notifyDataModified();
'@
Update-EditorSource $styleSource @'
									case IDC_FONT_COMBO :
										updateFontName();
										notifyDataModified();
										apply(GENERAL_CHANGE);
										break;
									case IDC_FONTSIZE_COMBO :
										updateFontSize();
										notifyDataModified();
										apply(GENERAL_CHANGE);
										break;
'@ @'
									case IDC_FONT_COMBO :
									case IDC_FONTSIZE_COMBO :
									{
										const bool commonFont = _currentLexerIndex == 0 &&
											getCurrentStyler()._styleDesc == L"Global override";
										const bool previousThemeDirty = _isThemeDirty;
										if (LOWORD(wParam) == IDC_FONT_COMBO) updateFontName();
										else updateFontSize();
										notifyDataModified();
										if (commonFont) _isThemeDirty = previousThemeDirty;
										apply(GENERAL_CHANGE);
										break;
									}
'@
Update-EditorSource $styleSource @'
	else
		style._fontSize = 0;
}

void WordStyleDlg::updateExtension()
'@ @'
	else
		style._fontSize = 0;

	if (_currentLexerIndex == 0 && style._styleDesc == L"Global override")
	{
		if (style._fontSize <= 0) style._fontSize = 12;
		NppParameters::getInstance().getGlobalOverrideStyle().sasFontSize = style._fontSize;
		setVisualFromStyleList();
	}
}

void WordStyleDlg::updateExtension()
'@
Update-EditorSource $styleSource @'
	auto iFontSel = ::SendMessage(_hFontNameCombo, CB_GETCURSEL, 0, 0);
	auto* fnStr = reinterpret_cast<wchar_t*>(::SendMessage(_hFontNameCombo, CB_GETITEMDATA, iFontSel, 0));
	style._fontName = fnStr;
'@ @'
	auto iFontSel = ::SendMessage(_hFontNameCombo, CB_GETCURSEL, 0, 0);
	if (iFontSel == CB_ERR) return;
	auto* fnStr = reinterpret_cast<wchar_t*>(::SendMessage(_hFontNameCombo, CB_GETITEMDATA, iFontSel, 0));
	style._fontName = fnStr;
	if (_currentLexerIndex == 0 && style._styleDesc == L"Global override")
	{
		auto& params = NppParameters::getInstance();
		if (style._fontName.empty())
			style._fontName = params.isInFontList(L"D2Coding") ? L"D2Coding" : L"Consolas";
		params.getGlobalOverrideStyle().sasFontName = style._fontName;
		setVisualFromStyleList();
	}
'@
Update-EditorSource $styleSource @'
	::SendDlgItemMessage(_hSelf, IDC_STYLES_LIST, LB_SETCURSEL, 0, 0);
	setVisualFromStyleList();
}
'@ @'
	// Make the independent editor font immediately visible in the Theme dialog.
	const LRESULT fontIndex = index == 0 ? ::SendDlgItemMessage(_hSelf, IDC_STYLES_LIST,
		LB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(L"Global override")) : LB_ERR;
	::SendDlgItemMessage(_hSelf, IDC_STYLES_LIST, LB_SETCURSEL, fontIndex == LB_ERR ? 0 : fontIndex, 0);
	setVisualFromStyleList();
}
'@
Update-EditorSource $viewSource @'
void ScintillaEditView::defineDocType(LangType typeDoc)
{
	StyleArray & stylers = NppParameters::getInstance().getMiscStylerArray();
	Style * pStyleDefault = stylers.findByID(STYLE_DEFAULT);
'@ @'
void ScintillaEditView::defineDocType(LangType typeDoc)
{
	auto& params = NppParameters::getInstance();
	StyleArray & stylers = params.getMiscStylerArray();
	Style * pStyleDefault = stylers.findByID(STYLE_DEFAULT);
	const Style* overrideStyle = stylers.findByName(L"Global override");
	const Style* activeFont = params.getGlobalOverrideStyle().enableFont && overrideStyle ?
		overrideStyle : pStyleDefault;
	// DirectWrite's system collection need not contain GDI private fonts.
	// Use GDI for D2Coding and restore the user's renderer for other families.
	const int requested = params.getNppGUI()._writeTechnologyEngine;
	const int technology = (activeFont && activeFont->_fontName == L"D2Coding") ||
		requested >= directWriteTechnologyUnavailable ? SC_TECHNOLOGY_DEFAULT : requested;
	if (execute(SCI_GETTECHNOLOGY) != technology)
		execute(SCI_SETTECHNOLOGY, technology);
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
