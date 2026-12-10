"""Interfaz del brazo de 2 GDL. Ejecutar desde la raíz del repositorio:

    python -m interfaz
"""

import sys

from PySide6.QtWidgets import QApplication

from .ventana import Ventana


def main():
    app = QApplication(sys.argv)
    app.setStyle('Fusion')
    ventana = Ventana()
    ventana.show()
    sys.exit(app.exec())


if __name__ == '__main__':
    main()
