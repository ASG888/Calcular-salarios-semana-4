using Calcular_salarios.CSharpVersion.Models;
using Calcular_salarios.CSharpVersion.Services;

namespace Calcular_salarios.CSharpVersion.Endpoints;

public static class EmpleadosEndpoints
{
    public static IEndpointRouteBuilder MapEmpleadosEndpoints(this IEndpointRouteBuilder endpoints)
    {
        var group = endpoints.MapGroup("/api/empleados").WithTags("Empleados");

        group.MapGet("/", async (EmpleadosService service, CancellationToken cancellationToken) =>
            Results.Ok(await service.ObtenerAsync(cancellationToken)));

        group.MapGet("/sobre-minimo", async (EmpleadosService service, CancellationToken cancellationToken) =>
        {
            var empleados = await service.ObtenerAsync(cancellationToken);
            return Results.Ok(empleados.Where(empleado => empleado.SalarioNeto > service.SalarioMinimoParaFiltro));
        });

        group.MapPost("/", async (Empleado empleado, EmpleadosService service, CancellationToken cancellationToken) =>
        {
            if (string.IsNullOrWhiteSpace(empleado.Nombre) || empleado.SalarioBase < 0 || empleado.Descuento is < 0 or > 100)
            {
                return Results.ValidationProblem(new Dictionary<string, string[]>
                {
                    ["empleado"] = ["El nombre es obligatorio, el salario no puede ser negativo y el descuento debe estar entre 0 y 100."]
                });
            }

            var creado = await service.AgregarAsync(empleado, cancellationToken);
            return Results.Created($"/api/empleados/{creado.Id}", creado);
        });

        return endpoints;
    }
}
