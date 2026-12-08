using Calcular_salarios.CSharpVersion.Endpoints;
using Calcular_salarios.CSharpVersion.Services;

var builder = WebApplication.CreateBuilder(args);

builder.Services.AddHttpClient<EmpleadosService>((serviceProvider, client) =>
{
    var configuration = serviceProvider.GetRequiredService<IConfiguration>();
    var databaseUrl = configuration["Firebase:DatabaseUrl"]
        ?? "https://calcular-salarios-59ea9-default-rtdb.firebaseio.com";

    client.BaseAddress = new Uri($"{databaseUrl.TrimEnd('/')}/");
    client.DefaultRequestHeaders.Accept.ParseAdd("application/json");
});

var app = builder.Build();

app.MapGet("/", () => Results.Ok(new
{
    application = "Calcular salarios.CSharpVersion",
    description = "API de cálculo de salario neto para empleados"
}));
app.MapEmpleadosEndpoints();

app.Run();
