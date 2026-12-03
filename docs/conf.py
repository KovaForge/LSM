project = "LSM"
author = "janoschbl"
copyright = "2026, janoschbl"

extensions = [
    "myst_parser",
    "sphinx_copybutton",
    "sphinx_design",
]

myst_enable_extensions = ["colon_fence", "deflist"]
myst_heading_anchors = 3

exclude_patterns = ["_build"]

html_theme = "furo"
html_title = "LSM"
html_logo = "../assets/branding/lsm-logo.png"
html_favicon = "../assets/branding/lsm-logo.png"
html_theme_options = {
    "source_repository": "https://github.com/janoschbl/LSM/",
    "source_branch": "main",
    "source_directory": "docs/",
    "light_css_variables": {"color-brand-primary": "#2f54d4", "color-brand-content": "#2f54d4"},
    "dark_css_variables": {"color-brand-primary": "#a3e635", "color-brand-content": "#a3e635"},
    "footer_icons": [
        {
            "name": "GitHub",
            "url": "https://github.com/janoschbl/LSM",
            "html": "GitHub",
            "class": "",
        },
    ],
}
