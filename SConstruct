# SConstruct (NEUE VERSION - Basierend auf funktionierendem Beispiel)
import os
import sys

# Hole die konfigurierte Umgebung direkt von godot-cpp
# Übergib wichtige Argumente weiter, falls nötig (target, arch etc.)
# Standardmäßig wird godot-cpp jetzt debug bauen, da wir kein target übergeben?
# Sicherer: target explizit übergeben!
env = SConscript("gdextension/godot-cpp/SConstruct")


# --- Füge nur den Include-Pfad für UNSEREN Code hinzu ---
env.Append(CPPPATH=["src/cpp"])

# --- Unsere Quelldateien ---
sources = Glob('src/cpp/*.cpp')
if not sources:
    print("FEHLER: Keine .cpp Dateien im Ordner 'src/cpp/' gefunden!")
    Exit(1)

# --- Name und Pfad unserer Bibliothek ---
library_name = 'libraytracer_utils' # Dein Bibliotheksname
library_folder = 'bin' # Dein Ausgabeordner
library_path = os.path.join(library_folder, "{}{}{}".format(library_name, env["suffix"], env["SHLIBSUFFIX"]))

# --- Erstelle unsere Shared Library ---
# Keine expliziten LIBS/LIBPATH für godot-cpp mehr nötig!
library = env.SharedLibrary(library_path, sources)

Default(library)

# --- Clean Target (vereinfacht) ---
# Das Cleanen von godot-cpp muss separat erfolgen, wenn gewünscht
clean_files_platform = []
if sys.platform == 'win32':
   clean_files_platform = [library_path + '.pdb', library_path + '.lib']

Alias('clean', library, [env.Clean(library, Glob('src/cpp/*.obj'))] +
                         [env.Clean(library, f) for f in clean_files_platform])