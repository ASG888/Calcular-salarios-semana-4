using System.Net.Http.Json;
using Calcular_salarios.CSharpVersion.Models;

namespace Calcular_salarios.CSharpVersion.Services;

public sealed class EmpleadosService(HttpClient httpClient, IConfiguration configuration)
{
    private const string RutaEmpleados = "empleados.json";

    public async Task<IReadOnlyList<Empleado>> ObtenerAsync(CancellationToken cancellationToken = default)
    {
        var empleados = await httpClient.GetFromJsonAsync<Dictionary<string, Empleado>>(
            RutaEmpleados, cancellationToken);

        return empleados is null
            ? []
            : empleados.Reverse().Select(par => par.Value with { Id = par.Key }).ToList();
    }

    public async Task<Empleado> AgregarAsync(Empleado empleado, CancellationToken cancellationToken = default)
    {
        using var response = await httpClient.PostAsJsonAsync(RutaEmpleados, empleado, cancellationToken);
        response.EnsureSuccessStatusCode();

        var resultado = await response.Content.ReadFromJsonAsync<Dictionary<string, string>>(cancellationToken);
        return empleado with { Id = resultado?.GetValueOrDefault("name") };
    }

    public decimal SalarioMinimoParaFiltro => configuration.GetValue<decimal?>("SalaryFilter:MinimumNetSalary") ?? 50_000m;
}
