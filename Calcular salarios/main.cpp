#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <regex>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

struct Empleado {
	std::string id;
	std::string nombre;
	double salarioBase = 0.0;
	double descuento = 0.0;

	double salarioNeto() const {
		return salarioBase - (salarioBase * descuento / 100.0);
	}
};

struct Nodo {
	Empleado empleado;
	Nodo* anterior = nullptr;
	Nodo* siguiente = nullptr;
};

class ListaEmpleados {
private:
	Nodo* inicio = nullptr;
	Nodo* final = nullptr;

public:
	ListaEmpleados() = default;
	ListaEmpleados(const ListaEmpleados&) = delete;
	ListaEmpleados& operator=(const ListaEmpleados&) = delete;

	ListaEmpleados(ListaEmpleados&& otra) noexcept : inicio(otra.inicio), final(otra.final) {
		otra.inicio = nullptr;
		otra.final = nullptr;
	}

	ListaEmpleados& operator=(ListaEmpleados&& otra) noexcept {
		if (this != &otra) {
			limpiar();
			inicio = otra.inicio;
			final = otra.final;
			otra.inicio = nullptr;
			otra.final = nullptr;
		}
		return *this;
	}

	~ListaEmpleados() {
		limpiar();
	}

	void insertarAlInicio(const Empleado& empleado) {
		Nodo* nuevo = new Nodo{empleado, nullptr, inicio};
		if (inicio) inicio->anterior = nuevo;
		else final = nuevo;
		inicio = nuevo;
	}

	void insertarAlFinal(const Empleado& empleado) {
		Nodo* nuevo = new Nodo{empleado, final, nullptr};
		if (final) final->siguiente = nuevo;
		else inicio = nuevo;
		final = nuevo;
	}

	bool eliminarPorNombre(const std::string& nombre) {
		Nodo* actual = inicio;
		while (actual && actual->empleado.nombre != nombre) actual = actual->siguiente;
		if (!actual) return false;
		if (actual->anterior) actual->anterior->siguiente = actual->siguiente;
		else inicio = actual->siguiente;
		if (actual->siguiente) actual->siguiente->anterior = actual->anterior;
		else final = actual->anterior;
		delete actual;
		return true;
	}

	const Empleado* buscarPorNombre(const std::string& nombre) const {
		Nodo* actual = inicio;
		while (actual) {
			if (actual->empleado.nombre == nombre) return &actual->empleado;
			actual = actual->siguiente;
		}
		return nullptr;
	}

	std::size_t contar() const {
		std::size_t cantidad = 0;
		Nodo* actual = inicio;
		while (actual) {
			++cantidad;
			actual = actual->siguiente;
		}
		return cantidad;
	}

	void recorrer(const std::function<void(const Empleado&)>& accion) const {
		Nodo* actual = inicio;
		while (actual) {
			accion(actual->empleado);
			actual = actual->siguiente;
		}
	}

	void recorrerInverso(const std::function<void(const Empleado&)>& accion) const {
		Nodo* actual = final;
		while (actual) {
			accion(actual->empleado);
			actual = actual->anterior;
		}
	}

private:
	void limpiar() {
		while (inicio) {
			Nodo* siguiente = inicio->siguiente;
			delete inicio;
			inicio = siguiente;
		}
		final = nullptr;
	}
};

struct RespuestaHttp {
	DWORD estado = 0;
	std::string cuerpo;
	std::string error;
};

const std::string RUTA_EMPLEADOS = "/empleados.json";

std::string urlBase() {
    char* configurada = nullptr;
    size_t longitud = 0;
    if (_dupenv_s(&configurada, &longitud, "FIREBASE_DATABASE_URL") == 0 && configurada != nullptr && *configurada != '\0') {
        std::string resultado(configurada);
        free(configurada);
        return resultado;
    }
    free(configurada);
    return "https://calcular-salarios-59ea9-default-rtdb.firebaseio.com";
}

std::wstring ampliar(const std::string& texto) {
	if (texto.empty()) return {};
	int longitud = MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0);
	std::wstring resultado(static_cast<size_t>(longitud - 1), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, texto.c_str(), -1, resultado.data(), longitud);
	return resultado;
}

std::string reducir(const std::wstring& texto) {
	if (texto.empty()) return {};
	int longitud = WideCharToMultiByte(CP_UTF8, 0, texto.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string resultado(static_cast<size_t>(longitud - 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, texto.c_str(), -1, resultado.data(), longitud, nullptr, nullptr);
	return resultado;
}

std::string escaparJson(const std::string& texto) {
	std::string resultado;
	for (char caracter : texto) {
		switch (caracter) {
		case '"': resultado += "\\\""; break;
		case '\\': resultado += "\\\\"; break;
		case '\n': resultado += "\\n"; break;
		case '\r': resultado += "\\r"; break;
		case '\t': resultado += "\\t"; break;
		default: resultado += caracter; break;
		}
	}
	return resultado;
}

std::string desescaparJson(const std::string& texto) {
	std::string resultado;
	bool escapado = false;
	for (char caracter : texto) {
		if (escapado) {
			switch (caracter) {
			case 'n': resultado += '\n'; break;
			case 'r': resultado += '\r'; break;
			case 't': resultado += '\t'; break;
			default: resultado += caracter; break;
			}
			escapado = false;
		} else if (caracter == '\\') {
			escapado = true;
		} else {
			resultado += caracter;
		}
	}
	return resultado;
}

bool analizarUrl(const std::string& url, std::wstring& host, std::wstring& ruta) {
	const std::string prefijo = "https://";
	if (url.rfind(prefijo, 0) != 0) return false;
	size_t inicioRuta = url.find('/', prefijo.size());
	std::string hostTexto = inicioRuta == std::string::npos
		? url.substr(prefijo.size())
		: url.substr(prefijo.size(), inicioRuta - prefijo.size());
	ruta = ampliar(inicioRuta == std::string::npos ? "/" : url.substr(inicioRuta));
	host = ampliar(hostTexto);
	return !host.empty();
}

RespuestaHttp solicitar(const std::wstring& metodo, const std::string& ruta, const std::string* cuerpo = nullptr) {
	RespuestaHttp respuesta;
	std::wstring host;
	std::wstring rutaBase;
	if (!analizarUrl(urlBase(), host, rutaBase)) {
		respuesta.error = "La URL de Firebase no es valida.";
		return respuesta;
	}

	HINTERNET sesion = WinHttpOpen(L"CalcularSalarios/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
		WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!sesion) {
		respuesta.error = "No se pudo iniciar WinHTTP.";
		return respuesta;
	}
	HINTERNET conexion = WinHttpConnect(sesion, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
	HINTERNET solicitud = conexion ? WinHttpOpenRequest(conexion, metodo.c_str(), ampliar(ruta).c_str(),
		nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
	if (!solicitud) {
		respuesta.error = "No se pudo conectar con Firebase.";
		if (conexion) WinHttpCloseHandle(conexion);
		WinHttpCloseHandle(sesion);
		return respuesta;
	}

	const wchar_t* encabezados = L"Content-Type: application/json\r\nAccept: application/json\r\n";
	const void* datos = cuerpo ? cuerpo->data() : nullptr;
	DWORD longitud = cuerpo ? static_cast<DWORD>(cuerpo->size()) : 0;
	BOOL enviado = WinHttpSendRequest(solicitud, encabezados, static_cast<DWORD>(-1),
		const_cast<void*>(datos), longitud, longitud, 0);
	if (enviado) enviado = WinHttpReceiveResponse(solicitud, nullptr);

	if (!enviado) {
		respuesta.error = "Error de comunicacion con Firebase (" + std::to_string(GetLastError()) + ").";
	} else {
		DWORD tamanoEstado = sizeof(respuesta.estado);
		WinHttpQueryHeaders(solicitud, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			WINHTTP_HEADER_NAME_BY_INDEX, &respuesta.estado, &tamanoEstado, WINHTTP_NO_HEADER_INDEX);
		DWORD disponible = 0;
		while (WinHttpQueryDataAvailable(solicitud, &disponible) && disponible > 0) {
			std::string bloque(disponible, '\0');
			DWORD leidos = 0;
			if (!WinHttpReadData(solicitud, bloque.data(), disponible, &leidos)) break;
			respuesta.cuerpo.append(bloque.data(), leidos);
		}
		if (respuesta.estado < 200 || respuesta.estado >= 300) {
			respuesta.error = "Firebase respondio HTTP " + std::to_string(respuesta.estado) + ": " + respuesta.cuerpo;
		}
	}

	WinHttpCloseHandle(solicitud);
	WinHttpCloseHandle(conexion);
	WinHttpCloseHandle(sesion);
	return respuesta;
}

std::string campoTexto(const std::string& objeto, const std::string& campo) {
	std::regex expresion("\\\"" + campo + "\\\"\\s*:\\s*\\\"((?:\\\\.|[^\\\"])*)\\\"");
	std::smatch coincidencia;
	return std::regex_search(objeto, coincidencia, expresion) ? desescaparJson(coincidencia[1].str()) : "";
}

double campoNumero(const std::string& objeto, const std::string& campo) {
	std::regex expresion("\\\"" + campo + "\\\"\\s*:\\s*(-?[0-9]+(?:\\.[0-9]+)?)");
	std::smatch coincidencia;
	if (!std::regex_search(objeto, coincidencia, expresion)) return -1.0;
	try { return std::stod(coincidencia[1].str()); } catch (...) { return -1.0; }
}

ListaEmpleados leerEmpleados() {
	RespuestaHttp respuesta = solicitar(L"GET", RUTA_EMPLEADOS);
	if (!respuesta.error.empty()) {
		std::cerr << "Error al consultar empleados: " << respuesta.error << "\n";
		return {};
	}
	if (respuesta.cuerpo == "null" || respuesta.cuerpo.empty()) return {};

	std::vector<Empleado> empleados;
	std::regex objeto("\\\"([^\\\"]+)\\\"\\s*:\\s*\\{([^{}]*)\\}");
	for (std::sregex_iterator iter(respuesta.cuerpo.begin(), respuesta.cuerpo.end(), objeto), fin; iter != fin; ++iter) {
		const std::string contenido = (*iter)[2].str();
		Empleado empleado;
		empleado.id = (*iter)[1].str();
		empleado.nombre = campoTexto(contenido, "nombre");
		empleado.salarioBase = campoNumero(contenido, "salarioBase");
		empleado.descuento = campoNumero(contenido, "descuento");
		if (!empleado.nombre.empty() && empleado.salarioBase >= 0.0 && empleado.descuento >= 0.0) {
			empleados.push_back(empleado);
		}
	}
	std::reverse(empleados.begin(), empleados.end());

	ListaEmpleados lista;
	for (const Empleado& empleado : empleados) {
		lista.insertarAlFinal(empleado);
	}
	return lista;
}

bool agregarEmpleado(Empleado& empleado) {
	std::ostringstream json;
	json << std::fixed << std::setprecision(2)
		<< "{\"nombre\":\"" << escaparJson(empleado.nombre)
		<< "\",\"salarioBase\":" << empleado.salarioBase
		<< ",\"descuento\":" << empleado.descuento << "}";
	const std::string payload = json.str();
	RespuestaHttp respuesta = solicitar(L"POST", RUTA_EMPLEADOS, &payload);
	if (!respuesta.error.empty()) {
		std::cerr << "Error al guardar empleado: " << respuesta.error << "\n";
		return false;
	}
	empleado.id = campoTexto(respuesta.cuerpo, "name");
	if (empleado.id.empty()) {
		std::cerr << "Error al guardar empleado: Firebase no devolvio el identificador.\n";
		return false;
	}
	return true;
}

bool eliminarEmpleado(const Empleado& empleado) {
	if (empleado.id.empty()) return false;
	const std::string ruta = RUTA_EMPLEADOS + "/" + empleado.id + ".json";
	RespuestaHttp respuesta = solicitar(L"DELETE", ruta);
	if (!respuesta.error.empty()) {
		std::cerr << "Error al eliminar empleado: " << respuesta.error << "\n";
		return false;
	}
	return true;
}

std::string leerTexto(const std::string& mensaje) {
	std::string valor;
	do {
		std::cout << mensaje;
		std::getline(std::cin, valor);
		if (valor.empty()) std::cout << "El valor no puede estar vaci­o.\n";
	} while (valor.empty() && std::cin);
	return valor;
}

double leerNumero(const std::string& mensaje, double minimo, double maximo) {
	std::string entrada;
	double valor;
	while (true) {
		std::cout << mensaje;
		std::getline(std::cin, entrada);
		std::replace(entrada.begin(), entrada.end(), ',', '.');
		std::istringstream flujo(entrada);
		char sobrante;
		if ((flujo >> valor) && !(flujo >> sobrante) && valor >= minimo && valor <= maximo) return valor;
		std::cout << "Introduce un numero entre " << minimo << " y " << maximo << ".\n";
	}
}

void mostrarEmpleados(const ListaEmpleados& empleados, bool soloMayores, bool inverso = false) {
	bool encontrados = false;
	std::cout << "\n--- Empleados" << (soloMayores ? " con salario neto superior a RD$50,000" : "")
		<< (inverso ? " (fin a inicio)" : " (inicio a fin)") << " ---\n";
	auto mostrar = [&](const Empleado& empleado) {
		if (soloMayores && empleado.salarioNeto() <= 50000.0) return;
		encontrados = true;
		std::cout << "Nombre: " << empleado.nombre
			<< " | Base: RD$" << std::fixed << std::setprecision(2) << empleado.salarioBase
			<< " | Descuento: " << empleado.descuento << "%"
			<< " | Neto: RD$" << empleado.salarioNeto() << "\n";
	};
	if (inverso) empleados.recorrerInverso(mostrar);
	else empleados.recorrer(mostrar);
	if (!encontrados) std::cout << "No se encontraron empleados.\n";
}

int main() {
	SetConsoleOutputCP(CP_UTF8);
	std::cout << "CALCULO DE SALARIO NETO PARA EMPLEADOS\n";
	std::cout << "Base de datos: " << urlBase() << "\n";
	ListaEmpleados empleados = leerEmpleados();

	while (true) {
		std::cout << "\n1. Insertar empleado al inicio de la lista\n"
			<< "2. Insertar empleado al final de la lista\n"
			<< "3. Eliminar empleado por nombre\n"
			<< "4. Recorrer empleados de inicio a fin\n"
			<< "5. Recorrer empleados de fin a inicio\n"
			<< "6. Buscar empleado por nombre\n"
			<< "7. Contar empleados de la lista\n"
			<< "8. Mostrar empleados con neto superior a RD$50,000\n"
			<< "0. Salir\nOpcion: ";
		std::string opcion;
		std::getline(std::cin, opcion);
		if (opcion == "0") break;
		if (opcion == "1" || opcion == "2") {
			Empleado empleado;
			empleado.nombre = leerTexto("Nombre: ");
			empleado.salarioBase = leerNumero("Salario base (RD$): ", 0.0, 1000000000.0);
			empleado.descuento = leerNumero("Porcentaje de descuento (0-100): ", 0.0, 100.0);
			if (agregarEmpleado(empleado)) {
				if (opcion == "1") empleados.insertarAlInicio(empleado);
				else empleados.insertarAlFinal(empleado);
				std::cout << "Empleado guardado correctamente.\n";
			}
		} else if (opcion == "3") {
			std::string nombre = leerTexto("Nombre del empleado a eliminar: ");
			const Empleado* empleado = empleados.buscarPorNombre(nombre);
			if (!empleado) {
				std::cout << "Empleado no encontrado.\n";
			} else if (eliminarEmpleado(*empleado)) {
				empleados.eliminarPorNombre(nombre);
				std::cout << "Empleado eliminado correctamente.\n";
			}
		} else if (opcion == "4") {
			mostrarEmpleados(empleados, false);
		} else if (opcion == "5") {
			mostrarEmpleados(empleados, false, true);
		} else if (opcion == "6") {
			std::string nombre = leerTexto("Nombre del empleado a buscar: ");
			const Empleado* empleado = empleados.buscarPorNombre(nombre);
			if (!empleado) {
				std::cout << "Empleado no encontrado.\n";
			} else {
				std::cout << "Encontrado - Nombre: " << empleado->nombre
					<< " | Base: RD$" << std::fixed << std::setprecision(2) << empleado->salarioBase
					<< " | Descuento: " << empleado->descuento << "%"
					<< " | Neto: RD$" << empleado->salarioNeto() << "\n";
			}
		} else if (opcion == "7") {
			std::cout << "Cantidad de empleados: " << empleados.contar() << "\n";
		} else if (opcion == "8") {
			mostrarEmpleados(empleados, true);
		} else {
			std::cout << "Opcion no valida.\n";
		}
	}
	return 0;
}