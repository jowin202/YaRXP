# Builds the manual (yarxp_manual.pdf). Screenshots: screenshots/make_screenshots.sh
all: yarxp_manual.pdf

yarxp_manual.pdf: yarxp_manual.tex images/*
	latexmk -pdf -interaction=nonstopmode -halt-on-error yarxp_manual.tex

clean:
	latexmk -c yarxp_manual.tex
